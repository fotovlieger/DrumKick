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
    assert(centeredViewEndMs(1000.0, 5000.0) == 3500.0);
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

    // Marker snapping to the nearest 1/16 within the click tolerance.
    assert(std::abs(snapToSixteenthMs(1100.0, 1000.0, 500.0, 30.0) - 1125.0) < 1e-9);
    assert(std::abs(snapToSixteenthMs(1120.0, 1000.0, 500.0, 10.0) - 1125.0) < 1e-9);
    assert(std::abs(snapToSixteenthMs(1150.0, 1000.0, 500.0, 10.0) - 1150.0) < 1e-9);
    assert(std::abs(snapToSixteenthMs(1000.0, 1000.0, 500.0, 0.0) - 1000.0) < 1e-9);

    assert(niceTickMs(5000.0) == 1000.0);
    assert(niceTickMs(120000.0) == 15000.0);
    assert(niceTickMs(500.0) == 100.0);

    // Nearest beat offsets.
    assert(std::abs(nearestBeatOffsetMs(5000.0, 5000.0, 500.0)) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(5010.0, 5000.0, 500.0) - 10.0) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(4990.0, 5000.0, 500.0) + 10.0) < 1e-9);
    assert(std::abs(nearestBeatOffsetMs(5490.0, 5000.0, 500.0) + 10.0) < 1e-9);

    // Timing mismatch classification boundaries and colors.
    {
        assert(TimingMismatch(0.0).classification() == TimingMismatchClass::Excellent);
        assert(TimingMismatch(-9.9).classification() == TimingMismatchClass::Excellent);
        assert(std::abs(TimingMismatch(-9.9).mismatchMs() + 9.9) < 1e-9);
        assert(TimingMismatch(-9.9).color() == 0xff4caf50u);
        assert(TimingMismatch(-9.9).description() == "Excellent");

        assert(TimingMismatch(10.0).classification() == TimingMismatchClass::Good);
        assert(TimingMismatch(24.9).classification() == TimingMismatchClass::Good);
        assert(TimingMismatch(24.9).color() == 0xffffe04du);
        assert(TimingMismatch(24.9).description() == "Good");

        assert(TimingMismatch(25.0).classification() == TimingMismatchClass::Ok);
        assert(TimingMismatch(39.9).classification() == TimingMismatchClass::Ok);
        assert(TimingMismatch(39.9).color() == 0xffff9e2eu);
        assert(TimingMismatch(39.9).description() == "Ok");

        assert(TimingMismatch(40.0).classification() == TimingMismatchClass::Sloppy);
        assert(TimingMismatch(99.9).classification() == TimingMismatchClass::Sloppy);
        assert(TimingMismatch(99.9).color() == 0xffff4d4du);
        assert(TimingMismatch(99.9).description() == "Sloppy");

        assert(TimingMismatch(100.0).classification() == TimingMismatchClass::Missed);
        assert(TimingMismatch(-250.0).classification() == TimingMismatchClass::Missed);
        assert(std::abs(TimingMismatch(-250.0).mismatchMs() + 250.0) < 1e-9);
        assert(std::abs(TimingMismatch(37.5).mismatchMs() - 37.5) < 1e-9);
        assert(TimingMismatch(100.0).color() == 0xff4db8ffu);
        assert(TimingMismatch(100.0).description() == "Missed");
        assert(std::abs(TimingMismatch(-250.0).magnitudeMs() - 250.0) < 1e-9);
    }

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

        const auto migrated = kitFromLanes({ 36, 60, 38, 36 });
        assert(migrated.size() == 3);
        assert(migrated[0].id == "kick" && migrated[0].note == 36);
        assert(migrated[1].id == "legacy.60" && migrated[1].note == 60);
        assert(kitDrumName(migrated[1]) == "Note 60");
        assert(migrated[2].id == "snare.head" && migrated[2].note == 38);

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

        const auto tomLanes = kitFromLanes({ 48, 47, 50, 45, 58, 43, 41 });
        assert(tomLanes.size() == 4);
        assert(tomLanes[0].id == "tom.high" && tomLanes[0].note == 48);
        assert(tomLanes[1].id == "tom.mid" && tomLanes[1].note == 47);
        assert(tomLanes[2].id == "tom.low" && tomLanes[2].note == 45);
        assert(tomLanes[3].id == "tom.floor" && tomLanes[3].note == 58);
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
        assert(patternLoopSteps(-1, 16) == patternStepsPerBar);
        assert(buildPatternClicks({}).maxStep == -1);
    }

    // 16th-note step scheduler fires once per 16th and wraps across two measures.
    {
        StepScheduler steps;
        steps.sampleRate = 400.0;
        steps.reset();
        int fired = 0;
        for (int sample = 0; sample < 1650; ++sample) {
            const int step = steps.advance(120.0, 32);
            if (step >= 0) {
                assert(step == fired % 32);
                assert(sample % 50 == 0);
                ++fired;
            }
        }
        assert(fired == 33);
    }

    std::cout << "DrumKick logic tests passed\n";
    return 0;
}
