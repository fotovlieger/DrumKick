// MainComponent audio callback, metronome state and timer updates.
#include "MainComponent.h"

#include <cmath>

void MainComponent::prepareToPlay(int, double sampleRate) {
    scheduler.sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    scheduler.reset();
    metro.beat.store(-1, std::memory_order_relaxed);
    metro.lastBeatMs.store(0.0, std::memory_order_relaxed);
    metro.runStartMs.store(0.0, std::memory_order_relaxed);
    restartFlag.store(true, std::memory_order_relaxed);
    resetClick();
}

void MainComponent::releaseResources() {}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& info) {
    info.clearActiveBufferRegion();

    if (! metro.running.load(std::memory_order_relaxed))
        return;

    if (restartFlag.exchange(false, std::memory_order_relaxed)) {
        scheduler.reset();
        resetClick();
    }

    scheduler.bpm = static_cast<double>(metro.bpm.load(std::memory_order_relaxed));
    scheduler.beatsPerBar = juce::jmax(1, metro.beatsPerBar.load(std::memory_order_relaxed));
    if (scheduler.nextBeat >= scheduler.beatsPerBar)
        scheduler.nextBeat = 0;

    const double blockStartMs = juce::Time::getMillisecondCounterHiRes();
    const double msPerSample = 1000.0 / scheduler.sampleRate;
    const float gain = 0.35f;
    const float twoPi = juce::MathConstants<float>::twoPi;

    for (int i = 0; i < info.numSamples; ++i) {
        const int firedBeat = scheduler.advance();
        if (firedBeat >= 0) {
            clickSamplesTotal = juce::jmax(1, static_cast<int>(scheduler.sampleRate * 0.055));
            clickSamplesLeft = clickSamplesTotal;
            clickPhase = 0.0f;
            clickFreq = firedBeat == 0 ? 1760.0f : 1100.0f;

            const double beatTimeMs = blockStartMs + static_cast<double>(i) * msPerSample;
            metro.beat.store(firedBeat, std::memory_order_relaxed);
            metro.beatPeriodMs.store(60000.0 / drumkick::clampBpm(scheduler.bpm),
                                     std::memory_order_relaxed);
            metro.lastBeatMs.store(beatTimeMs, std::memory_order_relaxed);

            // Beat 0 anchors the graph's time origin for the take.
            if (firedBeat == 0 && metro.runStartMs.load(std::memory_order_relaxed) <= 0.0)
                metro.runStartMs.store(beatTimeMs, std::memory_order_relaxed);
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
    const auto text = graph.isStopped() ? juce::String("Start") : juce::String("Stop");
    if (startButton.getButtonText() != text)
        startButton.setButtonText(text);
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

    metroButton.setToggleState(shouldRun, juce::dontSendNotification);

    // Timing stats only cover the current metronome run.
    {
        const juce::SpinLock::ScopedLockType lock(timingLock);
        timing.reset();
    }
    repaint();
}

void MainComponent::toggleMetronome() {
    if (graph.isStopped())
        return;

    setMetronomeRunning(! metro.running.load(std::memory_order_relaxed));
}

void MainComponent::handleStoppedChanged(bool stoppedNow) {
    if (stoppedNow) {
        metronomeWasRunningBeforeStop = metro.running.load(std::memory_order_relaxed);

        if (metronomeWasRunningBeforeStop)
            setMetronomeRunning(false);
    }
    else {
        if (metronomeWasRunningBeforeStop)
            setMetronomeRunning(true);

        metronomeWasRunningBeforeStop = false;
    }

    updateStartButton();
}

void MainComponent::timerCallback() {
    drainPendingMidiHits();

    double latencyMs = 0.0;

    if (auto* device = deviceManager.getCurrentAudioDevice()) {
        const double sampleRate = device->getCurrentSampleRate();
        const int latencySamples = device->getOutputLatencyInSamples();

        if (sampleRate > 0.0 && latencySamples > 0)
            latencyMs = juce::jlimit(0.0, 500.0, 1000.0 * latencySamples / sampleRate);
    }

    metro.outputLatencyMs.store(latencyMs, std::memory_order_relaxed);

    const double runStart = metro.runStartMs.load(std::memory_order_relaxed);
    if (runStart > 0.0 && runStart != lastRunStartSeen) {
        lastRunStartSeen = runStart;
        gridOriginMs = runStart + latencyMs;
    }

    updateGraphGrid();

    repaint(beatArea);
    updateStartButton();

    const double zoomNow = graph.getVisibleMs();
    if (std::abs(zoomNow - lastSavedZoom) > 0.5) {
        lastSavedZoom = zoomNow;
        settings.setValue("zoom", zoomNow);
    }

   #if JUCE_ANDROID
    const auto midiStatus = getAndroidMidiStatus();
    if (statusLabel.getText() != midiStatus)
        statusLabel.setText(midiStatus, juce::dontSendNotification);
   #else
    if (--midiRefreshCountdown <= 0) {
        midiRefreshCountdown = 30;
        refreshMidiInputs();
    }
   #endif

    const bool running = metro.running.load(std::memory_order_relaxed);
    juce::String timingText;

    if (! running) {
        timingText = "Metronome timing: stopped";
    }
    else {
        drumkick::TimingStats snapshot;
        {
            const juce::SpinLock::ScopedLockType lock(timingLock);
            snapshot = timing;
        }

        if (snapshot.count == 0)
            timingText = juce::String::formatted("Hit --   Jitter --   n=0   comp %d ms",
                                                 juce::roundToInt(latencyMs));
        else
            timingText = juce::String::formatted("Hit %+d ms   Jitter %d ms   n=%d   comp %d ms",
                                                 juce::roundToInt(snapshot.last),
                                                 juce::roundToInt(snapshot.jitterMs()),
                                                 snapshot.count,
                                                 juce::roundToInt(latencyMs));
    }

    if (timingLabel.getText() != timingText)
        timingLabel.setText(timingText, juce::dontSendNotification);
}
