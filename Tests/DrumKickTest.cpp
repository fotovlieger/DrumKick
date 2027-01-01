#include "DrumLogic.h"

#include <array>
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace drumkick;

    assert(samplesPerBeat(120.0, 48000.0) == 24000.0);
    assert(samplesPerBeat(60.0, 44100.0) == 44100.0);
    assert(samplesPerBeat(5.0, 100.0) == samplesPerBeat(20.0, 100.0));
    assert(samplesPerBeat(1000.0, 100.0) == samplesPerBeat(400.0, 100.0));
    assert(compensatedOutputLatencyMs(40.0, 0.0) == 40.0);
    assert(compensatedOutputLatencyMs(40.0, 10.0) == 50.0);
    assert(compensatedOutputLatencyMs(0.0, -10.0) == 0.0);
    assert(compensatedOutputLatencyMs(950.0, 100.0) == 1000.0);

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
    assert(std::abs(cursorViewEndMs(1000.0, 5000.0) - (1000.0 + 5000.0 * 2.0 / 3.0)) < 1e-9);
    assert(std::abs(visibleMsToFitFromCursor(3000.0) - 4500.0) < 1e-9);
    {
        const double cursorMs = 1000.0, visibleMs = 5000.0;
        const double endMs = cursorViewEndMs(cursorMs, visibleMs);
        const double fraction = (cursorMs - (endMs - visibleMs)) / visibleMs;
        assert(std::abs(fraction - 1.0 / 3.0) < 1e-9);
    }
    assert(displayBarNumber(-2) == -2);
    assert(displayBarNumber(-1) == -1);
    assert(displayBarNumber(0) == 1);
    assert(displayBarNumber(1) == 2);

    {
        const double oldEnd = 10000.0, oldVis = 5000.0, focal = 7500.0;
        const double newEnd = zoomViewEndMs(oldEnd, oldVis, 2500.0, focal);
        const double newFrac = (focal - (newEnd - 2500.0)) / 2500.0;
        assert(std::abs(newFrac - 0.5) < 1e-9);
        assert(std::abs(newEnd - 8750.0) < 1e-9);
    }
    assert(std::abs(zoomViewEndMs(10000.0, 5000.0, 2500.0, 10000.0) - 10000.0) < 1e-9);

    assert(std::abs(clampViewEndMs(50000.0, 5000.0, 200000.0, 0.0) - 85000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(300000.0, 5000.0, 200000.0, 0.0) - 200000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(120000.0, 5000.0, 200000.0, 0.0) - 120000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(0.0, bufferMs, 200000.0, 0.0) - 200000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(0.0, 5000.0, 200000.0, 140000.0) - 140000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(150000.0, 5000.0, 200000.0, 140000.0) - 150000.0) < 1e-9);
    assert(std::abs(clampViewEndMs(0.0, 5000.0, 10000.0, 20000.0) - 10000.0) < 1e-9);

    // Marker snapping to the nearest grid line within the click tolerance.
    assert(std::abs(snapToPatternGridMs(1100.0, 1000.0, 500.0, 3, 30.0) - 1125.0) < 1e-9);
    assert(std::abs(snapToPatternGridMs(1120.0, 1000.0, 500.0, 3, 10.0) - 1125.0) < 1e-9);
    assert(std::abs(snapToPatternGridMs(1150.0, 1000.0, 500.0, 3, 10.0) - 1150.0) < 1e-9);
    assert(std::abs(snapToPatternGridMs(1000.0, 1000.0, 500.0, 3, 0.0) - 1000.0) < 1e-9);
    assert(std::abs(snapToPatternGridMs(1160.0, 1000.0, 500.0, 4, 30.0) - 3500.0 / 3.0) < 1e-9);
    assert(std::abs(snapToPatternGridMs(1100.0, 1000.0, 500.0, 4, 30.0) - 1100.0) < 1e-9);
    assert(std::abs(snapToPatternGridMs(1320.0, 1000.0, 500.0, 8, 30.0) - 4000.0 / 3.0) < 1e-9);

    assert(niceTickMs(5000.0) == 1000.0);
    assert(niceTickMs(120000.0) == 15000.0);
    assert(niceTickMs(500.0) == 100.0);

    // Nearest beat offsets.
    assert(std::abs(nearestBeatOffsetMs(5000.0, 5000.0, 500.0)) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(5010.0, 5000.0, 500.0) - 10.0) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(4990.0, 5000.0, 500.0) + 10.0) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(5490.0, 5000.0, 500.0) + 10.0) < 1e-9);

    assert(timingErrorClass(0.0) == TimingErrorClass::Perfect);
    assert(timingErrorClass(-11.9) == TimingErrorClass::Perfect);
    assert(timingErrorClass(12.0) == TimingErrorClass::Good);
    assert(timingErrorClass(24.9) == TimingErrorClass::Good);
    assert(timingErrorClass(-25.0) == TimingErrorClass::Ok);
    assert(timingErrorClass(39.9) == TimingErrorClass::Ok);
    assert(timingErrorClass(40.0) == TimingErrorClass::Bad);
    assert(timingErrorClass(-100.0) == TimingErrorClass::Bad);
    assert(timingErrorClass(100.1) == TimingErrorClass::Missed);
    assert(std::abs(timingErrorBarHeight(50.0, 100.0f) - 50.0f) < 1e-6f);
    assert(std::abs(timingErrorBarHeight(-70.0, 100.0f) - 70.0f) < 1e-6f);
    assert(std::abs(timingErrorBarHeight(90.0, 100.0f) - 70.0f) < 1e-6f);

    // Rolling timing stats: offsets 10, -10, 10 -> mean 10/3, RMS 10.
    {
        TimingStats stats;
        stats.add(10.0, 1000.0);
        stats.add(-10.0, 2000.0);
        stats.add(10.0, 3000.0);
        assert(stats.count == 3);
        assert(std::abs(stats.last - 10.0) < 1e-9);
        assert(std::abs(stats.mean - 10.0 / 3.0) < 1e-9);
        assert(std::abs(stats.rmsErrorMs() - 10.0) < 1e-6);
        assert(std::abs(stats.consistencyMs - std::sqrt(800.0 / 9.0)) < 1e-6);
        stats.prune(6001.0);
        assert(stats.count == 2);
        assert(std::abs(stats.mean) < 1e-9);
        assert(std::abs(stats.rmsErrorMs() - 10.0) < 1e-6);
        assert(std::abs(stats.consistencyMs - 10.0) < 1e-6);
        stats.prune(8001.0);
        assert(stats.count == 0);
        assert(stats.rmsErrorMs() == 0.0);
        assert(stats.consistencyMs == 0.0);
        stats.reset();
        assert(stats.count == 0);
        assert(stats.last == 0.0);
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
    // Pattern step <-> time mapping on a 1/48 grid (12 steps per beat).
    assert(patternStepsPerBeat == 12);
    assert(patternStepsPerBar == 48);
    assert(patternLoopDurationMs({}, 500.0, 4) == 0.0);
    assert(std::abs(patternLoopDurationMs({ { 36, 0 } }, 500.0, 4) - 2000.0) < 1e-9);
    assert(std::abs(patternLoopDurationMs({ { 36, 48 } }, 500.0, 4) - 4000.0) < 1e-9);
    assert(std::abs(patternStepToTimeMs(12, 0.0, 500.0) - 500.0) < 1e-9);
    assert(std::abs(patternStepToTimeMs(3, 0.0, 500.0) - 125.0) < 1e-9);
    assert(std::abs(patternStepToTimeMs(4, 0.0, 500.0) - 500.0 / 3.0) < 1e-9);
    assert(patternStepAtTimeMs(500.0, 0.0, 500.0) == 12);
    assert(patternStepAtTimeMs(0.0, 0.0, 500.0) == 0);
    assert(patternStepAtTimeMs(-100.0, 0.0, 500.0) == 0);
    assert(patternStepAtTimeMs(99999.0, 0.0, 500.0) == 2400);
    assert(patternSnapStep(1, 3) == 0);
    assert(patternSnapStep(2, 3) == 3);
    assert(patternSnapStep(4, 3) == 3);
    assert(patternSnapStep(1, 4) == 0);
    assert(patternSnapStep(2, 4) == 4);
    assert(patternSnapStep(5, 4) == 4);
    assert(patternSnapStep(6, 4) == 8);
    assert(patternSnapStep(4, 8) == 8);
    assert(patternGridChoices.size() == 6);
    assert(defaultPatternGridQuantum == 3);

    for (const auto& choice : patternGridChoices)
        assert(patternStepsPerBar % choice.quantum == 0);

    assert(normalizePatternGridQuantum(8) == 8);
    assert(normalizePatternGridQuantum(0) == defaultPatternGridQuantum);
    assert(normalizePatternGridQuantum(99) == defaultPatternGridQuantum);
    assert(std::string(patternGridLabel(2)) == "1/16T");
    assert(std::string(patternGridLabel(8)) == "1/4T");
    assert(patternStepScaleForVersion(1) == 3);
    assert(patternStepScaleForVersion(2) == 1);

    // Live pattern matching: nearest unused event within +/-100ms.
    {
        const std::vector<PatternHit> pattern { { 36, 0 }, { 36, 12 } };
        std::vector<PatternEventKey> used;
        PatternEventKey key;
        double errorMs = 0.0;
        double eventTimeMs = 0.0;
        assert(findNearestPatternEvent(pattern, 36, 10.0, 0.0, 500.0, 4, used,
                                       key, errorMs, eventTimeMs));
        assert(key == (PatternEventKey { 0, 0 }));
        assert(std::abs(errorMs - 10.0) < 1e-9);
        assert(std::abs(eventTimeMs) < 1e-9);
        used.push_back(key);
        assert(! findNearestPatternEvent(pattern, 36, 12.0, 0.0, 500.0, 4, used,
                                         key, errorMs, eventTimeMs));
        assert(findNearestPatternEvent(pattern, 36, 490.0, 0.0, 500.0, 4, used,
                                       key, errorMs, eventTimeMs));
        assert(key == (PatternEventKey { 0, 1 }));
        assert(std::abs(errorMs + 10.0) < 1e-9);
        used.push_back(key);
        assert(findNearestPatternEvent(pattern, 36, 2010.0, 0.0, 500.0, 4, used,
                                       key, errorMs, eventTimeMs));
        assert(key == (PatternEventKey { 1, 0 }));
        assert(std::abs(errorMs - 10.0) < 1e-9);
        assert(! findNearestPatternEvent(pattern, 38, 0.0, 0.0, 500.0, 4, used,
                                         key, errorMs, eventTimeMs));
    }

    // Service timestamps with a clock offset remove dispatch jitter.
    {
        MidiServiceClock clock;
        const double offsetMs = 500.0;
        const double first = clock.estimateEventMs(1000.0, 1000.0 - offsetMs - 2.0);
        assert(std::abs(first - 1000.0) < 1e-9);
        const double second = clock.estimateEventMs(1500.0, 1500.0 - offsetMs - 10.0);
        assert(std::abs(second - 1492.0) < 1e-9);
        const double third = clock.estimateEventMs(2000.0, 2000.0 - offsetMs - 2.0);
        assert(std::abs(third - 2000.0) < 1e-9);
        assert(clock.estimateEventMs(2500.0, 0.0) == 2500.0);
        assert(clock.estimateEventMs(5000.0, 2000.0) == 5000.0);
    }

    // MIDI hit queue preserves receipt timestamps and drops oldest entries when full.
    {
        MidiHitQueue queue;
        queue.push(36, 1000.5);
        queue.push(200, 1500.0);
        queue.push(38, 1100.25);
        const auto hits = queue.takeAll();
        assert(hits.size() == 2);
        assert(hits[0].note == 36 && std::abs(hits[0].timeMs - 1000.5) < 1e-9);
        assert(hits[1].note == 38 && std::abs(hits[1].timeMs - 1100.25) < 1e-9);
        assert(queue.takeAll().empty());

        for (int i = 0; i < midiHitQueueCapacity + 5; ++i)
            queue.push(i % 128, static_cast<double>(i));

        const auto wrapped = queue.takeAll();
        assert(static_cast<int>(wrapped.size()) == midiHitQueueCapacity);
        assert(wrapped.front().note == 5 && std::abs(wrapped.front().timeMs - 5.0) < 1e-9);
        assert(wrapped.back().note == (midiHitQueueCapacity + 4) % 128);
        assert(std::abs(wrapped.back().timeMs - static_cast<double>(midiHitQueueCapacity + 4)) < 1e-9);
    }

    // Interval formatting: always numeric with three decimals.
    assert(formatSecondsInterval(500.0) == "0.500");
    assert(formatSecondsInterval(250.0) == "0.250");
    assert(formatSecondsInterval(2000.0) == "2.000");
    assert(formatNoteInterval(500.0, 500.0) == "1.000");
    assert(formatNoteInterval(250.0, 500.0) == "0.500");
    assert(formatNoteInterval(125.0, 500.0) == "0.250");
    assert(formatNoteInterval(750.0, 500.0) == "1.500");
    assert(formatNoteInterval(330.0, 500.0) == "0.660");

    // Common drum catalog: names, articulation variants and unique common notes.
    {
        const auto& catalog = drumCatalog();
        assert(catalog.size() >= 20);
        std::array<bool, 128> seenNotes {};
        for (const auto& definition : catalog) {
            assert(definition.id != nullptr && definition.name != nullptr);
            assert(! seenNotes[static_cast<size_t>(definition.defaultNote)]);
            seenNotes[static_cast<size_t>(definition.defaultNote)] = true;
        }
        const auto* crash1Bow = findCatalogDrum("crash1.bow");
        const auto* crash1Edge = findCatalogDrum("crash1.edge");
        const auto* crash2Bow = findCatalogDrum("crash2.bow");
        const auto* crash2Edge = findCatalogDrum("crash2.edge");
        const auto* rideBell = findCatalogDrum("ride.bell");
        assert(crash1Bow != nullptr && crash1Bow->defaultNote == 49);
        assert(std::string(crash1Bow->name) == "Crash 1 Bow");
        assert(crash1Edge != nullptr && crash1Edge->defaultNote == 55);
        assert(std::string(crash1Edge->name) == "Crash 1 Edge");
        assert(crash2Bow != nullptr && crash2Bow->defaultNote == 57);
        assert(crash2Edge != nullptr && crash2Edge->defaultNote == 52);
        assert(rideBell != nullptr && rideBell->defaultNote == 53);
        const auto* crash1Bell = findCatalogDrum("crash1.bell");
        const auto* crash2Bell = findCatalogDrum("crash2.bell");
        assert(crash1Bell != nullptr && crash1Bell->defaultNote == 54);
        assert(std::string(crash1Bell->name) == "Crash 1 Bell");
        assert(crash2Bell != nullptr && crash2Bell->defaultNote == 56);
        assert(std::string(crash2Bell->name) == "Crash 2 Bell");
        assert(findCatalogDrum("ride.bow") != nullptr);
        assert(findCatalogDrumByName("crash 1 edge") == crash1Edge);
        assert(kitDrumName({ "snare.head", 42 }) == "Snare Head");
        assert(kitDrumName({ "legacy.41", 45 }) == "Low Floor Tom");

        const auto* highTom = findCatalogDrumByName("High Tom");
        const auto* midTom = findCatalogDrumByName("Mid Tom");
        const auto* lowTom = findCatalogDrumByName("Low Tom");
        const auto* floorTom = findCatalogDrumByName("Floor Tom");
        assert(highTom != nullptr && highTom->defaultNote == 50);
        assert(midTom != nullptr && midTom->defaultNote == 47);
        assert(lowTom != nullptr && lowTom->defaultNote == 45);
        assert(floorTom != nullptr && floorTom->defaultNote == 43);
        assert(findCatalogDrum("cowbell") == nullptr);
        assert(findCatalogDrum("hand-clap") == nullptr);
        assert(findCatalogDrum("tambourine") == nullptr);
        assert(findCatalogDrum("aux.head") == nullptr);
        assert(findCatalogDrum("aux.rim") == nullptr);
        assert(findCatalogDrum("tom1.rim") == nullptr);
        assert(findCatalogDrum("tom2.rim") == nullptr);
        assert(findCatalogDrum("tom3.rim") == nullptr);
        for (const auto& definition : catalog)
            assert(std::string(definition.category) != "Percussion");
    }

    // Kit persistence and migration from the old note-only lane list.
    {
        const auto kit = defaultKit();
        assert(kit.size() == 10);
        assert(kitDrumName(kit.front()) == "Ride Bow");
        assert(serializeKit(kit) == "ride.bow:51:1,hihat.open.bow:46:1,crash1.bow:49:1,hihat.pedal:44:1,tom.high:50:1,tom.low:45:1,tom.floor:43:1,hihat.closed.bow:42:1,snare.head:38:1,kick:36:1");

        std::vector<KitDrum> parsed;
        assert(parseKit(serializeKit(kit), parsed));
        assert(parsed.size() == kit.size());
        assert(parsed[1].id == "hihat.open.bow" && parsed[1].note == 46 && parsed[1].enabled);

        assert(parseKit("", parsed) && parsed.empty());
        assert(parseKit("kick:36,snare.head:38,kick:40,snare.rim:36,junk,bogus:999", parsed));
        assert(parsed.size() == 2);
        assert(parsed[0].id == "kick" && parsed[1].id == "snare.head");
        assert(parsed[0].enabled && parsed[1].enabled);
        assert(parseKit("kick:36:0,ride.bow:51:1,crash1.bell:54:x,snare.head:38:0", parsed));
        assert(parsed.size() == 3);
        assert(parsed[0].id == "kick" && ! parsed[0].enabled);
        assert(parsed[1].id == "ride.bow" && parsed[1].enabled);
        assert(parsed[2].id == "snare.head" && ! parsed[2].enabled);

        auto toggledKit = kit;
        toggledKit[0].enabled = false;
        toggledKit[3].enabled = false;
        std::vector<KitDrum> toggledParsed;
        assert(parseKit(serializeKit(toggledKit), toggledParsed));
        assert(toggledParsed == toggledKit);
        const auto visible = enabledKit(toggledKit);
        assert(visible.size() == kit.size() - 2);
        assert(visible.front().id == "hihat.open.bow");

        const auto sanitized = sanitizeKit({
            { "kick", 36 }, { "kick", 38 }, { "snare.head", 36 }, { "snare.head", 38 }
        });
        assert(sanitized.size() == 2);
        assert(sanitized[0].id == "kick" && sanitized[1].id == "snare.head");

        const auto upgraded = sanitizeKit({
            { "tom1.head", 48 }, { "tom2.rim", 47 }, { "tom3.head", 43 },
            { "floor-tom", 41 }, { "cowbell", 56 }, { "aux.rim", 28 }
        });
        assert(upgraded.size() == 3);
        assert(upgraded[0].id == "tom.high" && upgraded[0].note == 50);
        assert(upgraded[1].id == "tom.mid" && upgraded[1].note == 47);
        assert(upgraded[2].id == "tom.floor" && upgraded[2].note == 43);

        const auto movedFloorTom = sanitizeKit({ { "tom.floor", 41, false } });
        assert(movedFloorTom.size() == 1 && movedFloorTom[0].note == 41);
        assert(! movedFloorTom[0].enabled);
    }

    // Kit reordering preserves drum identities and notes.
    {
        auto kit = defaultKit();
        kit[2].enabled = false;
        const int last = static_cast<int>(kit.size()) - 1;
        moveKitDrum(kit, 0, last);
        assert(kit.front().id == "hihat.open.bow");
        assert(kit.back().id == "ride.bow" && kit.back().note == 51);
        assert(kit[1].id == "crash1.bow" && ! kit[1].enabled);
        moveKitDrum(kit, last, 1);
        assert(kit[1].id == "ride.bow");
        const auto unchanged = kit;
        moveKitDrum(kit, -1, 2);
        moveKitDrum(kit, 0, 99);
        assert(kit == unchanged);
        assert(kitHasNote(kit, 38));
        assert(kitHasNote(kit, 38, 8) == false);
        assert(kitHasNote(kit, 38, 0) == true);
    }

    // Metronome modes cycle off -> on -> bar -> pattern -> off.
    {
        auto mode = MetronomeMode::Off;
        assert(std::string(metronomeModeLabel(mode)) == "Off");
        mode = nextMetronomeMode(mode);
        assert(mode == MetronomeMode::On && std::string(metronomeModeLabel(mode)) == "On");
        mode = nextMetronomeMode(mode);
        assert(mode == MetronomeMode::Bar && std::string(metronomeModeLabel(mode)) == "Bar");
        mode = nextMetronomeMode(mode);
        assert(mode == MetronomeMode::Pattern && std::string(metronomeModeLabel(mode)) == "Pattern");
        mode = nextMetronomeMode(mode);
        assert(mode == MetronomeMode::Off && std::string(metronomeModeLabel(mode)) == "Off");
        assert(normalizeMetronomeMode(-1) == MetronomeMode::Off);
        assert(normalizeMetronomeMode(2) == MetronomeMode::Bar);
        assert(normalizeMetronomeMode(99) == MetronomeMode::Off);
    }

    // Pattern clicks cover every measure, collapse simultaneous hits and ignore bad steps.
    {
        const std::vector<PatternHit> hits {
            { 36, 0 }, { 42, 0 }, { 38, 4 }, { 42, 8 }, { 36, 15 },
            { 40, 17 }, { 38, 31 }, { 36, -1 }, { 36, patternClickStepCapacity }
        };
        const auto clicks = buildPatternClicks(hits);
        assert(clicks.maxStep == 31);
        assert(patternClicksAt(clicks, 0));
        assert(patternClicksAt(clicks, 4));
        assert(patternClicksAt(clicks, 8));
        assert(patternClicksAt(clicks, 15));
        assert(! patternClicksAt(clicks, 16));
        assert(patternClicksAt(clicks, 17));
        assert(patternClicksAt(clicks, 31));
        assert(! patternClicksAt(clicks, 32));
        assert(! patternClicksAt(clicks, -1));
        assert(patternLoopSteps(31, 16) == 32);
        assert(patternLoopSteps(15, 16) == 16);
        assert(patternLoopSteps(31, 12) == 36);
        assert(patternLoopSteps(-1, 48) == patternStepsPerBar);
        assert(patternLoopSteps(-1, 12) == 12);
        assert(buildPatternClicks({}).maxStep == -1);
    }

    // Per-bar pattern comparison: timing errors, missed and extra notes.
    {
        const std::vector<MidiHit> hits {
            { 36, 10.0 }, { 36, 490.0 }, { 40, 1200.0 }, { 36, 1980.0 }
        };
        const std::vector<PatternEvent> events {
            { 36, 0.0 }, { 36, 500.0 }, { 38, 1000.0 },
            { 36, 2000.0 }, { 36, 2500.0 }
        };
        const auto stats = computeBarPatternStats(hits, events, 0.0, 500.0, 4, 1980.0, 0, 1);
        assert(stats.size() == 2);
        assert(stats[0].barIndex == 0);
        assert(stats[0].matched == 2);
        assert(stats[0].missed == 1);
        assert(stats[0].extra == 1);
        assert(std::abs(stats[0].minErrorMs + 10.0) < 1e-9);
        assert(std::abs(stats[0].maxErrorMs - 10.0) < 1e-9);
        assert(std::abs(stats[0].meanErrorMs) < 1e-9);
        assert(std::abs(stats[0].rmsErrorMs - 10.0) < 1e-6);
        assert(std::abs(stats[0].consistencyMs - 10.0) < 1e-6);
        assert(stats[1].barIndex == 1);
        assert(stats[1].matched == 1);
        assert(stats[1].missed == 0);
        assert(stats[1].extra == 0);
        assert(std::abs(stats[1].meanErrorMs + 20.0) < 1e-9);
        assert(std::abs(stats[1].rmsErrorMs - 20.0) < 1e-6);
        assert(stats[1].consistencyMs == 0.0);

        const auto total = aggregateBarPatternStats(stats);
        assert(total.matched == 3);
        assert(total.missed == 1);
        assert(total.extra == 1);
        assert(std::abs(total.minErrorMs + 20.0) < 1e-9);
        assert(std::abs(total.maxErrorMs - 10.0) < 1e-9);
        assert(std::abs(total.meanErrorMs + 20.0 / 3.0) < 1e-9);
        assert(std::abs(total.rmsErrorMs - std::sqrt(200.0)) < 1e-6);
        assert(std::abs(total.consistencyMs - std::sqrt(1400.0) / 3.0) < 1e-6);
    }

    // 1/48 step scheduler fires once per 1/48 and wraps across the loop.
    {
        StepScheduler steps;
        steps.sampleRate = 1200.0;
        steps.reset();
        int fired = 0;
        for (int sample = 0; sample < 2450; ++sample) {
            const int step = steps.advance(120.0, 48);
            if (step >= 0) {
                assert(step == fired % 48);
                assert(sample % 50 == 0);
                ++fired;
            }
        }
        assert(fired == 49);
    }

    std::cout << "DrumKick logic tests passed\n";
    return 0;
}
