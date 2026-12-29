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


void MainComponent::resetSimulation() {
    simPrepared = false;
    simAnchorAtRunStart = false;
    simNextNoteIndex = 0;
    simAnchorMs = 0.0;
    simNotes.clear();
}

bool MainComponent::loadSimulationNotes() {
    simNotes.clear();

    if (lastReadSessionFile == juce::File() || ! lastReadSessionFile.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(lastReadSessionFile.loadFileAsString());
    auto* root = parsed.getDynamicObject();

    if (root == nullptr || root->getProperty("format").toString() != "DrumKickSession")
        return false;

    if (auto* notes = root->getProperty("notes").getArray()) {
        for (const auto& item : *notes) {
            auto* obj = item.getDynamicObject();

            if (obj == nullptr)
                continue;

            const int note = static_cast<int>(obj->getProperty("note"));
            const double timeMs = static_cast<double>(obj->getProperty("time"));

            if (note >= 0 && note < 128)
                simNotes.push_back({ note, timeMs });
        }
    }

    std::sort(simNotes.begin(), simNotes.end(),
              [](const drumkick::MidiHit& a, const drumkick::MidiHit& b) {
                  return a.timeMs < b.timeMs;
              });
    return ! simNotes.empty();
}

void MainComponent::tickSimulation(double nowMs) {
    if (graph.isStopped() || ! simButton.getToggleState())
        return;

    if (metro.running.load(std::memory_order_relaxed)
        && metro.runStartMs.load(std::memory_order_relaxed) <= 0.0)
        return;

    if (! simPrepared) {
        if (! loadSimulationNotes()) {
            simPrepared = true;
            return;
        }

        simNextNoteIndex = 0;
        simAnchorMs = simAnchorAtRunStart ? gridOriginMs : nowMs;
        simPrepared = true;
    }

    const double elapsedMs = nowMs - simAnchorMs;

    while (simNextNoteIndex < simNotes.size()
           && simNotes[simNextNoteIndex].timeMs <= elapsedMs) {
        const auto& note = simNotes[simNextNoteIndex];
        handleIncomingNote(note.note, simAnchorMs + note.timeMs);
        ++simNextNoteIndex;
    }
}

void MainComponent::recordHit(int note, double hitMs) {
    if (graph.isStopped())
        return;

    bool haveError = false;
    double errorMs = 0.0;
    const double beatMs = 60000.0 / drumkick::clampBpm(static_cast<double>(bpmSlider.getValue()));
    const int beatsPerBar = juce::jmax(1, metro.beatsPerBar.load(std::memory_order_relaxed));

    if (! activePatternHits.empty() && beatMs > 0.0) {
        const double oldestEvent = hitMs - 2.0 * drumkick::patternMatchWindowMs;

        for (size_t i = 0; i < liveUsedPatternEventTimes.size();) {
            if (liveUsedPatternEventTimes[i] < oldestEvent) {
                liveUsedPatternEventTimes.erase(liveUsedPatternEventTimes.begin()
                                                + static_cast<std::ptrdiff_t>(i));
                liveUsedPatternEvents.erase(liveUsedPatternEvents.begin()
                                            + static_cast<std::ptrdiff_t>(i));
            }
            else {
                ++i;
            }
        }

        drumkick::PatternEventKey key;
        double eventTimeMs = 0.0;

        if (drumkick::findNearestPatternEvent(activePatternHits, note, hitMs, gridOriginMs,
                                              beatMs, beatsPerBar, liveUsedPatternEvents, key,
                                              errorMs, eventTimeMs)) {
            liveUsedPatternEvents.push_back(key);
            liveUsedPatternEventTimes.push_back(eventTimeMs);
            haveError = true;
        }
    }
    else if (metro.running.load(std::memory_order_relaxed)) {
        const double beatRef = metro.lastBeatMs.load(std::memory_order_relaxed);
        const double period = metro.beatPeriodMs.load(std::memory_order_relaxed);
        const double latency = metro.outputLatencyMs.load(std::memory_order_relaxed);

        if (beatRef > 0.0 && period > 0.0) {
            errorMs = drumkick::nearestBeatOffsetMs(hitMs, beatRef + latency, period);
            haveError = true;
        }
    }

    graph.addHit(note, hitMs, haveError, errorMs);

    if (haveError) {
        const juce::SpinLock::ScopedLockType lock(timingLock);
        timing.add(errorMs, juce::Time::getMillisecondCounterHiRes());
    }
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
