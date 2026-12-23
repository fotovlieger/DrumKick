package com.drumkick.app;

import android.content.Context;
import android.content.SharedPreferences;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiManager;
import android.media.midi.MidiOutputPort;
import android.media.midi.MidiReceiver;
import android.os.Handler;
import android.os.Looper;

import java.util.ArrayList;
import java.util.List;

public final class AndroidMidi
{
    private static final Handler handler = new Handler (Looper.getMainLooper());
    private static final List<MidiOutputPort> openPorts = new ArrayList<>();

    private static final String PREFS_NAME = "DrumKick";
    private static final String KEY_DEVICE = "midi_device";

    private static MidiManager manager;
    private static MidiDevice currentDevice;
    private static int openingId = -1;
    private static String lastStatus = "";
    private static SharedPreferences prefs;
    private static String savedDeviceName;

    private static native void nativeNoteOn (int note, int velocity);
    private static native void nativeStatus (String status);

    private static final MidiReceiver receiver = new MidiReceiver()
    {
        private int runningStatus = 0;
        private int sysex = 0;
        private final int[] data = new int[2];
        private int dataCount = 0;

        @Override
        public void onSend (byte[] msg, int offset, int count, long timestamp)
        {
            final int end = offset + count;

            for (int i = offset; i < end; ++i)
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

                data[dataCount++] = b;

                if (dataCount == expected)
                {
                    if (type == 0x90 && data[1] > 0)
                        nativeNoteOn (data[0], data[1]);

                    dataCount = 0;
                }
            }
        }
    };

    private AndroidMidi()
    {
    }

    public static void start (Context context)
    {
        if (manager != null)
            return;

        prefs = context.getApplicationContext().getSharedPreferences (PREFS_NAME, Context.MODE_PRIVATE);
        savedDeviceName = prefs.getString (KEY_DEVICE, null);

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

        MidiDeviceInfo target = null;

        if (savedDeviceName != null)
        {
            for (MidiDeviceInfo info : manager.getDevices())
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
            for (MidiDeviceInfo info : manager.getDevices())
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
        openingId = target.getId();
        setStatus ("Opening MIDI...");

        manager.openDevice (target, device ->
        {
            openingId = -1;

            if (device == null)
            {
                setStatus ("MIDI open failed - reconnect drumkit");
                handler.post (AndroidMidi::refresh);
                return;
            }

            List<MidiOutputPort> ports = new ArrayList<>();

            for (int i = 0; i < device.getInfo().getOutputPortCount(); ++i)
            {
                MidiOutputPort port = device.openOutputPort (i);

                if (port != null)
                {
                    port.connect (receiver);
                    ports.add (port);
                }
            }

            if (ports.isEmpty())
            {
                try
                {
                    device.close();
                }
                catch (Exception ignored)
                {
                }

                setStatus ("No MIDI input ports");
                handler.post (AndroidMidi::refresh);
                return;
            }

            if (currentDevice != null)
                closeCurrent();

            currentDevice = device;
            openPorts.addAll (ports);

            final String connectedName = deviceName (device.getInfo());

            if (! connectedName.equals (savedDeviceName))
            {
                savedDeviceName = connectedName;

                if (prefs != null)
                    prefs.edit().putString (KEY_DEVICE, connectedName).commit();
            }

            setStatus ("MIDI: " + connectedName);
        }, handler);
    }

    private static void closeCurrent()
    {
        for (MidiOutputPort port : openPorts)
        {
            try
            {
                port.disconnect (receiver);
            }
            catch (Exception ignored)
            {
            }

            try
            {
                port.close();
            }
            catch (Exception ignored)
            {
            }
        }

        openPorts.clear();

        if (currentDevice != null)
        {
            try
            {
                currentDevice.close();
            }
            catch (Exception ignored)
            {
            }

            currentDevice = null;
        }

        openingId = -1;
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

        if (prefs != null)
            prefs.edit().remove (KEY_DEVICE).commit();
    }

    private static void setStatus (String status)
    {
        if (status.equals (lastStatus))
            return;

        lastStatus = status;
        nativeStatus (status);
    }
}
