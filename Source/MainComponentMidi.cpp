// MainComponent MIDI input handling, hit recording and kit application.
#include "MainComponent.h"

#include <algorithm>

void MainComponent::handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) {
    // Runs on the MIDI thread: only queue the receipt timestamp, never touch UI.
    if (message.isNoteOn())
        queueMidiHit(message.getNoteNumber(), juce::Time::getMillisecondCounterHiRes());
}

void MainComponent::drainPendingMidiHits() {
    // MIDI threads only queue timestamped hits; all UI work happens here.
    for (const auto& hit : takePendingMidiHits())
        handleIncomingNote(hit.note, hit.timeMs);
}

void MainComponent::handleIncomingNote(int note, double hitMs) {
    if (kitEditor.isLearning()) {
        kitEditor.handleMidiNote(note);
        return;
    }

    recordHit(note, hitMs);
}

void MainComponent::applyKit(std::vector<drumkick::KitDrum> newKit) {
    // Single entry point for kit edits: sanitize once, fan out to all views and
    // persist the normalized mapping.
    kit = drumkick::sanitizeKit(newKit);
    graph.setKit(kit);
    patternEditor.setKit(drumkick::enabledKit(kit));
    updatePatternSteps();
    kitEditor.setKit(kit);
    settings.setValue("kit", juce::String(drumkick::serializeKit(kit)));
    settings.saveIfNeeded();
}

void MainComponent::recordHit(int note, double hitMs) {
    if (graph.isStopped())
        return;

    graph.addHit(note, hitMs);

    if (! metro.running.load(std::memory_order_relaxed))
        return;

    const double beatRef = metro.lastBeatMs.load(std::memory_order_relaxed);
    const double period = metro.beatPeriodMs.load(std::memory_order_relaxed);
    const double latency = metro.outputLatencyMs.load(std::memory_order_relaxed);

    if (beatRef <= 0.0 || period <= 0.0)
        return;

    // Compare against the audible beat position, not the scheduled one; timing
    // stats cover only the current metronome run (cleared on start/stop).
    const double offset = drumkick::nearestBeatOffsetMs(hitMs, beatRef + latency, period);
    const juce::SpinLock::ScopedLockType lock(timingLock);
    timing.add(offset);
}

void MainComponent::refreshMidiInputs() {
    // Desktop hot-plug polling: drop inputs that disappeared and open every
    // newly available device (this app assumes exclusive use of MIDI inputs).
    const auto devices = juce::MidiInput::getAvailableDevices();

    for (auto it = midiInputs.begin(); it != midiInputs.end();) {
        const bool stillPresent = std::any_of(devices.begin(), devices.end(),
            [&](const juce::MidiDeviceInfo& d) { return d.identifier == it->identifier; });
        if (! stillPresent) {
            it->input->stop();
            it = midiInputs.erase(it);
        }
        else {
            ++it;
        }
    }

    for (const auto& device : devices) {
        const bool alreadyOpen = std::any_of(midiInputs.begin(), midiInputs.end(),
            [&](const OpenMidiInput& open) { return open.identifier == device.identifier; });
        if (alreadyOpen)
            continue;

        if (auto input = juce::MidiInput::openDevice(device.identifier, this)) {
            input->start();
            midiInputs.push_back({ device.identifier, device.name, std::move(input) });
        }
    }

    juce::StringArray names;
    for (const auto& open : midiInputs)
        names.add(open.name);

    const auto text = names.isEmpty()
                          ? juce::String("No MIDI input - connect drumkit")
                          : juce::String("MIDI: ") + names.joinIntoString(", ");
    if (statusLabel.getText() != text)
        statusLabel.setText(text, juce::dontSendNotification);
}
