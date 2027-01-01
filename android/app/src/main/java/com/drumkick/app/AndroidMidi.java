package com.drumkick.app;

import android.content.Context;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiManager;
import android.media.midi.MidiOutputPort;
import android.media.midi.MidiReceiver;
import android.os.Handler;
import android.os.Looper;

import org.json.JSONObject;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;

public final class AndroidMidi
{
    private static final Handler handler = new Handler (Looper.getMainLooper());
    private static final List<PortConnection> openConnections = new ArrayList<>();

    private static MidiManager manager;
    private static MidiDevice currentDevice;
    private static int openingId = -1;
    private static int openGeneration = 0;
    private static String lastStatus = "";
    private static File settingsFile;
    private static String savedDeviceName;

    private static native void nativeNoteOn (int note, int velocity, long timestamp);
    private static native void nativeStatus (String status);

    private static final class PortConnection
    {
        final MidiOutputPort port;
        final MidiReceiver receiver;

        PortConnection (MidiOutputPort portToUse, MidiReceiver receiverToUse)
        {
            port = portToUse;
            receiver = receiverToUse;
        }
    }

    private static MidiReceiver createReceiver()
    {
        return new MidiReceiver()
        {
            private int runningStatus = 0;
            private int sysex = 0;
            private final int[] data = new int[2];
            private int dataCount = 0;

            @Override
            public synchronized void onSend (byte[] msg, int offset, int count, long timestamp)
            {
                if (msg == null || count <= 0)
                    return;

                final int start = Math.max (0, offset);
                final int end = Math.min (msg.length, offset + count);

                for (int i = start; i < end; ++i)
                {
                    final int b = msg[i] & 0xff;

                    if (b >= 0xf8)
                        continue;

                    if (sysex != 0)
                    {
                        if (b == 0xf7)
                            sysex = 0;
                        continue;
                    }

                    if (b == 0xf0)
                    {
                        sysex = 1;
                        runningStatus = 0;
                        dataCount = 0;
                        continue;
                    }

                    if (b >= 0x80)
                    {
                        dataCount = 0;

                        if (b >= 0xf0)
                        {
                            runningStatus = 0;
                            continue;
                        }

                        runningStatus = b;
                        continue;
                    }

                    if (runningStatus == 0)
                        continue;

                    final int type = runningStatus & 0xf0;
                    final int expected = (type == 0xc0 || type == 0xd0) ? 1 : 2;

                    if (dataCount >= expected)
                        dataCount = 0;

                    data[dataCount++] = b;

                    if (dataCount == expected)
                    {
                        if (type == 0x90 && data[1] > 0)
                            nativeNoteOn (data[0], data[1], timestamp);

                        dataCount = 0;
                    }
                }
            }
        };
    }

    private AndroidMidi()
    {
    }

    public static void start (Context context)
    {
        if (manager != null)
            return;

        final Context appContext = context.getApplicationContext();
        settingsFile = new File (appContext.getFilesDir(), "midi.js");
        savedDeviceName = loadSavedDevice();

        try
        {
            appContext.deleteSharedPreferences ("DrumKick");
        }
        catch (Exception ignored)
        {
        }

        manager = (MidiManager) context.getApplicationContext().getSystemService (Context.MIDI_SERVICE);

        if (manager == null)
        {
            setStatus ("MIDI not supported");
            return;
        }

        manager.registerDeviceCallback (new MidiManager.DeviceCallback()
        {
            @Override
            public void onDeviceAdded (MidiDeviceInfo device)
            {
                handler.post (AndroidMidi::refresh);
            }

            @Override
            public void onDeviceRemoved (MidiDeviceInfo device)
            {
                handler.post (() ->
                {
                    if (currentDevice != null && currentDevice.getInfo().getId() == device.getId())
                        closeCurrent();

                    refresh();
                });
            }
        }, handler);

        refresh();
    }

    private static void refresh()
    {
        if (manager == null)
            return;

        final MidiDeviceInfo[] devices;

        try
        {
            devices = manager.getDevices();
        }
        catch (Exception e)
        {
            closeCurrent();
            setStatus ("MIDI unavailable");
            return;
        }

        MidiDeviceInfo target = null;

        if (savedDeviceName != null)
        {
            for (MidiDeviceInfo info : devices)
            {
                if (info.getOutputPortCount() > 0 && deviceName (info).equals (savedDeviceName))
                {
                    target = info;
                    break;
                }
            }
        }

        if (target == null)
        {
            for (MidiDeviceInfo info : devices)
            {
                if (info.getOutputPortCount() > 0)
                {
                    target = info;
                    break;
                }
            }
        }

        if (target == null)
        {
            closeCurrent();
            setStatus ("No MIDI input - connect drumkit");
            return;
        }

        if (currentDevice != null && currentDevice.getInfo().getId() == target.getId())
            return;

        if (openingId == target.getId())
            return;

        closeCurrent();

        final int targetId = target.getId();
        final int generation = ++openGeneration;
        openingId = targetId;
        setStatus ("Opening MIDI...");

        manager.openDevice (target, device ->
        {
            if (generation != openGeneration)
            {
                closeQuietly (device);
                return;
            }

            openingId = -1;

            if (device == null)
            {
                setStatus ("MIDI open failed - reconnect drumkit");
                handler.post (AndroidMidi::refresh);
                return;
            }

            if (! devicePresent (targetId))
            {
                closeQuietly (device);
                handler.post (AndroidMidi::refresh);
                return;
            }

            List<PortConnection> connections = new ArrayList<>();
            boolean failed = false;
            int portCount = 0;

            try
            {
                portCount = device.getInfo().getOutputPortCount();
            }
            catch (Exception e)
            {
                failed = true;
            }

            for (int i = 0; i < portCount && ! failed; ++i)
            {
                MidiOutputPort port = null;
                final MidiReceiver portReceiver = createReceiver();

                try
                {
                    port = device.openOutputPort (i);

                    if (port != null)
                    {
                        port.connect (portReceiver);
                        connections.add (new PortConnection (port, portReceiver));
                    }
                }
                catch (Exception e)
                {
                    failed = true;

                    if (port != null)
                    {
                        try
                        {
                            port.close();
                        }
                        catch (Exception ignored)
                        {
                        }
                    }
                }
            }

            if (failed || connections.isEmpty())
            {
                closeConnections (connections);
                closeQuietly (device);
                setStatus (failed ? "MIDI open failed - reconnect drumkit" : "No MIDI input ports");
                handler.post (AndroidMidi::refresh);
                return;
            }

            if (currentDevice != null)
                closeCurrent();

            currentDevice = device;
            openConnections.addAll (connections);

            final String connectedName = deviceName (device.getInfo());
            final boolean bluetooth = isBluetooth (device.getInfo());

            if (! connectedName.equals (savedDeviceName))
            {
                savedDeviceName = connectedName;
                saveSavedDevice (connectedName);
            }

            setStatus ("MIDI: " + connectedName + (bluetooth ? " (Bluetooth)" : ""));
        }, handler);
    }

    private static boolean devicePresent (int deviceId)
    {
        try
        {
            for (MidiDeviceInfo info : manager.getDevices())
            {
                if (info.getId() == deviceId)
                    return true;
            }
        }
        catch (Exception ignored)
        {
        }

        return false;
    }

    private static void closeConnections (List<PortConnection> connections)
    {
        for (PortConnection connection : connections)
        {
            try
            {
                connection.port.disconnect (connection.receiver);
            }
            catch (Exception ignored)
            {
            }

            try
            {
                connection.port.close();
            }
            catch (Exception ignored)
            {
            }
        }
    }

    private static void closeQuietly (MidiDevice device)
    {
        if (device == null)
            return;

        try
        {
            device.close();
        }
        catch (Exception ignored)
        {
        }
    }

    private static void closeCurrent()
    {
        ++openGeneration;
        openingId = -1;

        closeConnections (openConnections);
        openConnections.clear();

        if (currentDevice != null)
        {
            closeQuietly (currentDevice);
            currentDevice = null;
        }
    }

    private static boolean isBluetooth (MidiDeviceInfo info)
    {
        try
        {
            return info.getType() == MidiDeviceInfo.TYPE_BLUETOOTH;
        }
        catch (Throwable ignored)
        {
            return false;
        }
    }

    private static String deviceName (MidiDeviceInfo info)
    {
        String product = info.getProperties().getString (MidiDeviceInfo.PROPERTY_PRODUCT);
        String name = info.getProperties().getString (MidiDeviceInfo.PROPERTY_NAME);

        if (product != null && ! product.isEmpty())
            return product;

        if (name != null && ! name.isEmpty())
            return name;

        return "MIDI device";
    }

    public static void clearSavedDevice()
    {
        savedDeviceName = null;
        saveSavedDevice (null);
    }

    private static String loadSavedDevice()
    {
        if (settingsFile == null || ! settingsFile.exists())
            return null;

        try
        {
            final String text = new String (Files.readAllBytes (settingsFile.toPath()), StandardCharsets.UTF_8);
            final String device = new JSONObject (text).optString ("device", "");
            return device.isEmpty() ? null : device;
        }
        catch (Exception ignored)
        {
            return null;
        }
    }

    private static void saveSavedDevice (String device)
    {
        if (settingsFile == null)
            return;

        try
        {
            final JSONObject object = new JSONObject();
            object.put ("device", device == null ? "" : device);
            Files.write (settingsFile.toPath(), object.toString().getBytes (StandardCharsets.UTF_8));
        }
        catch (Exception ignored)
        {
        }
    }

    private static void setStatus (String status)
    {
        if (status.equals (lastStatus))
            return;

        lastStatus = status;
        nativeStatus (status);
    }
}
