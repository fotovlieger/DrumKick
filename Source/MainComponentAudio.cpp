// MainComponent audio callback, metronome state and timer updates.
#include "MainComponent.h"

#include <cmath>

void MainComponent::startAudioAndMidi() {
    if (startupStarted)
        return;

    startupStarted = true;
    setAudioChannels(0, 2);

   #if ! JUCE_ANDROID
    midiRefreshCountdown = 30;
    refreshMidiInputs();
   #endif
}

void MainComponent::prepareToPlay(int, double sampleRate) {
    scheduler.sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    scheduler.reset();
    stepScheduler.sampleRate = scheduler.sampleRate;
    stepScheduler.reset();
    metro.beat.store(-1, std::memory_order_relaxed);
    metro.lastBeatMs.store(0.0, std::memory_order_relaxed);
    metro.runStartMs.store(0.0, std::memory_order_relaxed);
    restartFlag.store(true, std::memory_order_relaxed);
    resetClick();
}

void MainComponent::releaseResources() {}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& info) {
    info.clearActiveBufferRegion();

    const bool running = metro.running.load(std::memory_order_relaxed);

    // Keep rendering while a click tail is still sounding after a stop, so the
    // oscillator envelope finishes instead of cutting abruptly (audible pop).
    if (! running && clickSamplesLeft <= 0)
        return;

    // One-shot reset at the start of each run.
    if (running && restartFlag.exchange(false, std::memory_order_relaxed)) {
        scheduler.reset();
        stepScheduler.reset();
        resetClick();
    }

    scheduler.bpm = static_cast<double>(metro.bpm.load(std::memory_order_relaxed));
    scheduler.beatsPerBar = juce::jmax(1, metro.beatsPerBar.load(std::memory_order_relaxed));
    if (scheduler.nextBeat >= scheduler.beatsPerBar)
        scheduler.nextBeat = 0;

    const auto mode = static_cast<drumkick::MetronomeMode>(
        metro.mode.load(std::memory_order_relaxed));
    drumkick::PatternClicks patternClicks;
    patternClicks.maxStep = metro.patternMaxStep.load(std::memory_order_relaxed);

    for (size_t i = 0; i < patternClicks.words.size(); ++i)
        patternClicks.words[i] = metro.patternClickWords[i].load(std::memory_order_relaxed);

    const int patternLoop = drumkick::patternLoopSteps(
        patternClicks.maxStep, scheduler.beatsPerBar * drumkick::patternStepsPerBeat);
    // blockStartMs is stamped once per callback; per-sample beat times are
    // derived from it. Device output latency is added later on the UI side.
    const double blockStartMs = juce::Time::getMillisecondCounterHiRes();
    const double msPerSample = 1000.0 / scheduler.sampleRate;
    const float gain = 0.35f;
    const float twoPi = juce::MathConstants<float>::twoPi;

    for (int i = 0; i < info.numSamples; ++i) {
        bool triggerClick = false;
        float triggerFreq = 1100.0f;

        if (running) {
            const int firedBeat = scheduler.advance();
            const int firedStep = stepScheduler.advance(scheduler.bpm, patternLoop);

            if (firedBeat >= 0) {
                const double beatTimeMs = blockStartMs + static_cast<double>(i) * msPerSample;
                metro.beat.store(firedBeat, std::memory_order_relaxed);
                metro.beatPeriodMs.store(60000.0 / drumkick::clampBpm(scheduler.bpm),
                                         std::memory_order_relaxed);
                metro.lastBeatMs.store(beatTimeMs, std::memory_order_relaxed);

                // Beat 0 anchors the graph's time origin for the take.
                if (firedBeat == 0 && metro.runStartMs.load(std::memory_order_relaxed) <= 0.0)
                    metro.runStartMs.store(beatTimeMs, std::memory_order_relaxed);
            }

            switch (mode) {
                case drumkick::MetronomeMode::Off:
                    break;
                case drumkick::MetronomeMode::On:
                    if (firedBeat >= 0) {
                        triggerClick = true;
                        triggerFreq = firedBeat == 0 ? 1760.0f : 1100.0f;
                    }
                    break;
                case drumkick::MetronomeMode::Bar:
                    if (firedBeat == 0) {
                        triggerClick = true;
                        triggerFreq = 1760.0f;
                    }
                    break;
                case drumkick::MetronomeMode::Pattern:
                    if (patternClicks.maxStep >= 0 && firedStep >= 0
                        && drumkick::patternClicksAt(patternClicks, firedStep)) {
                        triggerClick = true;
                        // Pattern mode uses one uniform tone for every hit.
                        triggerFreq = 1100.0f;
                    }
                    break;
            }
        }

        if (triggerClick) {
            clickSamplesTotal = juce::jmax(1, static_cast<int>(scheduler.sampleRate * 0.055));
            clickSamplesLeft = clickSamplesTotal;
            clickPhase = 0.0f;
            clickFreq = triggerFreq;
        }

        float sample = 0.0f;
        if (clickSamplesLeft > 0) {
            const float env = static_cast<float>(clickSamplesLeft) / static_cast<float>(clickSamplesTotal);
            sample = std::sin(clickPhase) * env * env * gain;
            clickPhase += twoPi * clickFreq / static_cast<float>(scheduler.sampleRate);
            --clickSamplesLeft;
        }

        for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
            info.buffer->setSample(ch, info.startSample + i, sample);
    }
}

void MainComponent::resetClick() {
    clickSamplesLeft = 0;
    clickSamplesTotal = 1;
    clickPhase = 0.0f;
    clickFreq = 1100.0f;
}

void MainComponent::updateStartButton() {
    const bool stopped = graph.isStopped();
    const auto text = stopped ? juce::String("Start") : juce::String("Stop");
    if (startButton.getButtonText() != text)
        startButton.setButtonText(text);

    if (sessionButton.isEnabled() != stopped)
        sessionButton.setEnabled(stopped);

    if (patternButton.isEnabled() != stopped)
        patternButton.setEnabled(stopped);

    if (kitButton.isEnabled() != stopped)
        kitButton.setEnabled(stopped);
}

void MainComponent::setMetronomeRunning(bool shouldRun) {
    if (metro.running.load(std::memory_order_relaxed) == shouldRun)
        return;

    if (shouldRun) {
        metro.lastBeatMs.store(0.0, std::memory_order_relaxed);
        metro.runStartMs.store(0.0, std::memory_order_relaxed);
        restartFlag.store(true, std::memory_order_relaxed);
        metro.running.store(true, std::memory_order_relaxed);
    }
    else {
        metro.running.store(false, std::memory_order_relaxed);
        metro.beat.store(-1, std::memory_order_relaxed);
        metro.lastBeatMs.store(0.0, std::memory_order_relaxed);
    }

    resetLiveTiming();
    uiRoot.repaint();
}

void MainComponent::setMetronomeMode(drumkick::MetronomeMode mode) {
    metro.mode.store(static_cast<int>(mode), std::memory_order_relaxed);
    metroButton.setModeLabel(drumkick::metronomeModeLabel(mode));
    metroButton.setToggleState(mode != drumkick::MetronomeMode::Off,
                               juce::dontSendNotification);
    settings.setValue("metronomeMode", static_cast<int>(mode));
    settings.saveIfNeeded();

    if (mode == drumkick::MetronomeMode::Off || graph.isStopped())
        setMetronomeRunning(false);
    else
        setMetronomeRunning(true);

    uiRoot.repaint();
}

void MainComponent::cycleMetronomeMode() {
    const auto current = static_cast<drumkick::MetronomeMode>(
        metro.mode.load(std::memory_order_relaxed));
    setMetronomeMode(drumkick::nextMetronomeMode(current));
}

void MainComponent::handleStoppedChanged(bool stoppedNow) {
    resetLiveTiming();
    resetSimulation();

    if (! stoppedNow && simButton.getToggleState())
        simAnchorAtRunStart = true;

    if (stoppedNow) {
        if (metro.running.load(std::memory_order_relaxed))
            setMetronomeRunning(false);
    }
    else {
        loadedSessionFileName.clear();
        updateWindowTitle();
        updateFilesLabel();

        if (static_cast<drumkick::MetronomeMode>(
                metro.mode.load(std::memory_order_relaxed))
            != drumkick::MetronomeMode::Off)
            setMetronomeRunning(true);
    }

    updateStartButton();
}

void MainComponent::timerCallback() {
    if (currentSafeAreaInsets() != appliedSafeAreaInsets)
        resized();

    // Output latency is measured on the message thread; storing it atomically
    // lets the audio thread keep running while the UI compensates timestamps.
    double reportedLatencyMs = 0.0;
    bool latencyKnown = false;
    bool bluetoothAudio = false;

    if (auto* device = deviceManager.getCurrentAudioDevice()) {
        const auto deviceName = device->getName();
        bluetoothAudio = deviceName.containsIgnoreCase("bluetooth")
                         || deviceName.containsIgnoreCase("a2dp");
        const double sampleRate = device->getCurrentSampleRate();
        const int latencySamples = device->getOutputLatencyInSamples();

        if (sampleRate > 0.0 && latencySamples > 0) {
            reportedLatencyMs = juce::jlimit(0.0, 500.0, 1000.0 * latencySamples / sampleRate);
            latencyKnown = true;
        }
    }

    reportedLatencyKnown = latencyKnown;
    audioIsBluetooth = bluetoothAudio;
    const double latencyMs = drumkick::compensatedOutputLatencyMs(reportedLatencyMs, audioTrimMs);
    metro.outputLatencyMs.store(latencyMs, std::memory_order_relaxed);

    const double runStart = metro.runStartMs.load(std::memory_order_relaxed);
    if (runStart > 0.0 && runStart != lastRunStartSeen) {
        lastRunStartSeen = runStart;
        lastGridOutputLatencyMs = latencyMs;
        gridOriginMs = runStart + latencyMs;
        resetLiveTiming();

        if (! graph.isStopped() && simButton.getToggleState()) {
            resetSimulation();
            simAnchorAtRunStart = true;
        }
    }
    else if (runStart > 0.0 && ! graph.isStopped()
             && (lastGridOutputLatencyMs < 0.0
                 || std::abs(latencyMs - lastGridOutputLatencyMs) >= 0.5)) {
        lastGridOutputLatencyMs = latencyMs;
        gridOriginMs = runStart + latencyMs;
    }

    updateGraphGrid();
    drainPendingMidiHits();
    tickSimulation(juce::Time::getMillisecondCounterHiRes());

    uiRoot.repaint(beatArea);
    updateStartButton();

    // Persist zoom only after it has been stable for ~0.5s, so pinch/drag
    // gestures don't trigger a settings write every frame.
    const double zoomNow = graph.getVisibleMs();
    if (std::abs(zoomNow - lastSavedZoom) > 0.5) {
        lastSavedZoom = zoomNow;
        settings.setValue("zoom", zoomNow);
        zoomSaveCountdown = 30;
    }
    else if (zoomSaveCountdown > 0 && --zoomSaveCountdown == 0) {
        settings.saveIfNeeded();
    }

   #if JUCE_ANDROID
    const auto midiStatus = getAndroidMidiStatus();
    if (midiStatusText != midiStatus)
        midiStatusText = midiStatus;
   #else
    if (--midiRefreshCountdown <= 0) {
        midiRefreshCountdown = 30;
        refreshMidiInputs();
    }
   #endif
    updateStatusLabel();

    drumkick::TimingSummary snapshot;
    {
        const juce::SpinLock::ScopedLockType lock(timingLock);
        timing.prune(juce::Time::getMillisecondCounterHiRes());
        snapshot = timing.summary();
    }
    graph.setLiveTimingStats(snapshot);

    juce::String compText;

    if (! reportedLatencyKnown && audioTrimMs == 0.0)
        compText = "comp ?";
    else if (! reportedLatencyKnown || audioIsBluetooth)
        compText = juce::String::formatted("comp ~%d ms?",
                                           juce::roundToInt(latencyMs));
    else
        compText = juce::String::formatted("comp %d ms", juce::roundToInt(latencyMs));

    juce::String timingText;

    if (graph.isStopped()) {
        timingText = "Metronome timing: stopped";
    }
    else if (snapshot.count == 0) {
        timingText = juce::String("Hit --   Mean --   Cons --   n=0   ") + compText;
    }
    else {
        timingText = juce::String::formatted("Hit %+d ms   Mean %+d ms   Cons %d ms   n=%d   ",
                                             juce::roundToInt(snapshot.last),
                                             juce::roundToInt(snapshot.mean),
                                             juce::roundToInt(snapshot.consistencyMs),
                                             snapshot.count)
                     + compText;
    }

    updateFilesLabel();

    if (timingLabel.getText() != timingText)
        timingLabel.setText(timingText, juce::dontSendNotification);
}
