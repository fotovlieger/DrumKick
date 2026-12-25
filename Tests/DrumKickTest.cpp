#include "DrumLogic.h"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace drumkick;

    assert(samplesPerBeat(120.0, 48000.0) == 24000.0);
    assert(samplesPerBeat(60.0, 44100.0) == 44100.0);
    assert(samplesPerBeat(5.0, 100.0) == samplesPerBeat(20.0, 100.0));
    assert(samplesPerBeat(1000.0, 100.0) == samplesPerBeat(400.0, 100.0));

    assert(drumName(36) == "Bass Drum 1");
    assert(drumName(38) == "Acoustic Snare");
    assert(drumName(200) == "Note 200");

    assert(std::abs(timeToX(1000.0, 1000.0, 5000.0, 100.0f, 500.0f) - 600.0f) < 0.001f);
    assert(std::abs(timeToX(0.0, 5000.0, 5000.0, 100.0f, 500.0f) - 100.0f) < 0.001f);

    // 120 bpm @ 100 Hz => one beat every 50 samples.
    BeatScheduler clock;
    clock.bpm = 120.0;
    clock.sampleRate = 100.0;
    clock.reset();

    int beatCount = 0;
    const int expected[] = { 0, 1, 2, 3, 0 };
    for (int sample = 0; sample < 250; ++sample) {
        const int fired = clock.advance();
        if (sample % 50 == 0) {
            assert(fired == expected[sample / 50]);
            ++beatCount;
        }
        else {
            assert(fired == -1);
        }
    }
    assert(beatCount == 5);

    // Tempo change takes effect on the next beat: 60 bpm @ 100 Hz => 100 samples.
    clock.bpm = 60.0;
    clock.reset();
    int first = -1, second = -1;
    for (int sample = 0; sample < 150; ++sample) {
        const int fired = clock.advance();
        if (fired >= 0) {
            if (first < 0) first = sample;
            else if (second < 0) second = sample;
        }
    }
    assert(first == 0);
    assert(second == 100);

    // Zoom range and focal-point anchoring.
    assert(clampVisibleMs(100.0) == minVisibleMs);
    assert(clampVisibleMs(500000.0) == maxVisibleMs);
    assert(clampVisibleMs(5000.0) == 5000.0);

    {
        const double oldEnd = 10000.0, oldVis = 5000.0, focal = 7500.0;
        const double newEnd = zoomViewEndMs(oldEnd, oldVis, 2500.0, focal);
        const double newFrac = (focal - (newEnd - 2500.0)) / 2500.0;
        assert(std::abs(newFrac - 0.5) < 1e-9);
        assert(std::abs(newEnd - 8750.0) < 1e-9);
    }
    assert(std::abs(zoomViewEndMs(10000.0, 5000.0, 2500.0, 10000.0) - 10000.0) < 1e-9);

    assert(std::abs(clampViewEndMs(50000.0, 5000.0, 200000.0) - 85000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(300000.0, 5000.0, 200000.0) - 200000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(120000.0, 5000.0, 200000.0) - 120000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(0.0, bufferMs, 200000.0) - 200000.0) < 1e-9);

    assert(niceTickMs(5000.0) == 1000.0);
    assert(niceTickMs(120000.0) == 15000.0);
    assert(niceTickMs(500.0) == 100.0);

    // Nearest beat offsets.
    assert(std::abs(nearestBeatOffsetMs(5000.0, 5000.0, 500.0)) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(5010.0, 5000.0, 500.0) - 10.0) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(4990.0, 5000.0, 500.0) + 10.0) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(5490.0, 5000.0, 500.0) + 10.0) < 1e-9);

    // Welford timing stats: offsets 10, -10, 10 -> mean 10/3, sample SD 11.547..
    {
        TimingStats stats;
        stats.add(10.0);
        stats.add(-10.0);
        stats.add(10.0);
        assert(stats.count == 3);
        assert(std::abs(stats.last - 10.0) < 1e-9);
        assert(std::abs(stats.mean - 10.0 / 3.0) < 1e-9);
        assert(std::abs(stats.jitterMs() - 11.547005383792516) < 1e-6);
        stats.reset();
        assert(stats.count == 0);
        assert(stats.jitterMs() == 0.0);
    }

    // 3/4 meter: beat indices wrap 0,1,2,0.
    {
        BeatScheduler waltz;
        waltz.bpm = 120.0;
        waltz.sampleRate = 100.0;
        waltz.beatsPerBar = 3;
        waltz.reset();
        const int expected[] = { 0, 1, 2, 0 };
        for (int sample = 0; sample < 200; ++sample) {
            const int fired = waltz.advance();
            if (sample % 50 == 0)
                assert(fired == expected[sample / 50]);
            else
                assert(fired == -1);
        }
    }
    // Lane list persistence serialisation / ordering.
    {
        const std::vector<int> lanes { 51, 42, 38, 36 };
        assert(serializeLanes(lanes) == "51,42,38,36");
        assert(parseLanes("51,42,38,36") == lanes);
        assert(parseLanes("36, 38,42,51") == std::vector<int>({ 36, 38, 42, 51 }));
        assert(parseLanes("").empty());
        assert(parseLanes("38,junk,999,-5,38,36") == std::vector<int>({ 38, 36 }));
    }

    // Pattern grid snapping to 1/16 lines, clamped to the bar.
    assert(patternStepsPerBar == 16);
    assert(patternStepAtX(-100.0f, 100.0f, 160.0f) == 0);
    assert(patternStepAtX(104.0f, 100.0f, 160.0f) == 0);
    assert(patternStepAtX(106.0f, 100.0f, 160.0f) == 1);
    assert(patternStepAtX(260.0f, 100.0f, 160.0f) == 15);
    assert(! defaultPatternLanes().empty());
    assert(std::abs(patternStepToTimeMs(4, 0.0, 500.0) - 500.0) < 1e-9);
    assert(patternStepAtTimeMs(500.0, 0.0, 500.0) == 4);
    assert(patternStepAtTimeMs(0.0, 0.0, 500.0) == 0);
    assert(patternStepAtTimeMs(-100.0, 0.0, 500.0) == 0);
    assert(patternStepAtTimeMs(99999.0, 0.0, 500.0) == 800);

    // Interval formatting: always numeric with three decimals.
    assert(formatSecondsInterval(500.0) == "0.500");
    assert(formatSecondsInterval(250.0) == "0.250");
    assert(formatSecondsInterval(2000.0) == "2.000");
    assert(formatNoteInterval(500.0, 500.0) == "1.000");
    assert(formatNoteInterval(250.0, 500.0) == "0.500");
    assert(formatNoteInterval(125.0, 500.0) == "0.250");
    assert(formatNoteInterval(750.0, 500.0) == "1.500");
    assert(formatNoteInterval(330.0, 500.0) == "0.660");

    std::cout << "DrumKick logic tests passed\n";
    return 0;
}
