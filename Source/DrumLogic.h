// Shared drum logic, kit metadata, and MIDI timing helpers.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace drumkick {
    inline constexpr int beatsPerBar = 4;
    inline constexpr double bufferMs = 120000.0;
    inline constexpr double minVisibleMs = 500.0;
    inline constexpr double maxVisibleMs = 120000.0;
    inline constexpr double defaultVisibleMs = 5000.0;
    inline constexpr int patternStepsPerBar = 16;

    struct PatternHit {
        int note;
        int step;
    };

    enum class MetronomeMode {
        Off,
        On,
        Bar,
        Pattern
    };

    inline const char* metronomeModeLabel(MetronomeMode mode) {
        switch (mode) {
            case MetronomeMode::Off: return "Off";
            case MetronomeMode::On: return "On";
            case MetronomeMode::Bar: return "Bar";
            case MetronomeMode::Pattern: return "Pattern";
        }
        return "Off";
    }

    inline MetronomeMode nextMetronomeMode(MetronomeMode mode) {
        switch (mode) {
            case MetronomeMode::Off: return MetronomeMode::On;
            case MetronomeMode::On: return MetronomeMode::Bar;
            case MetronomeMode::Bar: return MetronomeMode::Pattern;
            case MetronomeMode::Pattern: return MetronomeMode::Off;
        }
        return MetronomeMode::Off;
    }

    inline constexpr int patternClickWordCount = 16;
    inline constexpr int patternClickStepCapacity = patternClickWordCount * 64;

    struct PatternClicks {
        std::array<std::uint64_t, patternClickWordCount> words {};
        int maxStep = -1;
    };

    inline PatternClicks buildPatternClicks(const std::vector<PatternHit>& hits) {
        PatternClicks clicks;

        for (const auto& hit : hits) {
            if (hit.step < 0 || hit.step >= patternClickStepCapacity)
                continue;

            clicks.words[static_cast<size_t>(hit.step / 64)]
                |= std::uint64_t { 1 } << (hit.step % 64);
            clicks.maxStep = std::max(clicks.maxStep, hit.step);
        }

        return clicks;
    }

    inline bool patternClicksAt(const PatternClicks& clicks, int step) {
        if (step < 0 || step >= patternClickStepCapacity)
            return false;

        return (clicks.words[static_cast<size_t>(step / 64)]
                & (std::uint64_t { 1 } << (step % 64))) != 0;
    }

    inline int patternLoopSteps(int maxStep, int stepsPerBar) {
        if (maxStep < 0 || stepsPerBar <= 0)
            return patternStepsPerBar;

        return ((maxStep / stepsPerBar) + 1) * stepsPerBar;
    }

    struct MidiHit {
        int note = 0;
        double timeMs = 0.0;
    };

    inline constexpr int midiHitQueueCapacity = 4096;

    class MidiHitQueue {
    public:
        void push(int note, double timeMs) {
            if (note < 0 || note >= 128)
                return;

            const std::lock_guard<std::mutex> lock(mutex);

            if (count == midiHitQueueCapacity) {
                head = (head + 1) % midiHitQueueCapacity;
                --count;
            }

            const int tail = (head + count) % midiHitQueueCapacity;
            hits[static_cast<size_t>(tail)] = { note, timeMs };
            ++count;
        }

        std::vector<MidiHit> takeAll() {
            const std::lock_guard<std::mutex> lock(mutex);
            std::vector<MidiHit> result;
            result.reserve(static_cast<size_t>(count));

            for (int i = 0; i < count; ++i)
                result.push_back(hits[static_cast<size_t>((head + i) % midiHitQueueCapacity)]);

            head = 0;
            count = 0;
            return result;
        }

    private:
        std::mutex mutex;
        std::array<MidiHit, midiHitQueueCapacity> hits {};
        int head = 0;
        int count = 0;
    };

    inline std::vector<int> defaultPatternLanes() {
        return { 36, 38, 42, 46, 49 };
    }

    inline int patternStepAtX(float x, float graphX, float graphW) {
        if (graphW <= 0.0f)
            return 0;

        const double position = (static_cast<double>(x) - static_cast<double>(graphX))
                                / static_cast<double>(graphW) * patternStepsPerBar;
        return std::clamp(static_cast<int>(std::lround(position)), 0, patternStepsPerBar - 1);
    }

    inline double patternStepToTimeMs(int step, double originMs, double beatMs) {
        return originMs + static_cast<double>(step) * beatMs * 0.25;
    }

    inline int patternStepAtTimeMs(double timeMs, double originMs, double beatMs) {
        if (beatMs <= 0.0)
            return 0;

        const double position = (timeMs - originMs) / (beatMs * 0.25);
        return std::max(0, static_cast<int>(std::lround(position)));
    }

    inline double clampBpm(double bpm) {
        return std::clamp(bpm, 20.0, 400.0);
    }

    inline double samplesPerBeat(double bpm, double sampleRate) {
        return 60.0 / clampBpm(bpm) * sampleRate;
    }

    // Maps a hit at hitMs onto a rolling graph whose right edge is nowMs.
    inline float timeToX(double hitMs, double nowMs, double windowMs, float graphX, float graphW) {
        const double age = nowMs - hitMs;
        return graphX + graphW - static_cast<float>(age / windowMs * graphW);
    }

    inline double clampVisibleMs(double visibleMs) {
        return std::clamp(visibleMs, minVisibleMs, maxVisibleMs);
    }

    inline double centeredViewEndMs(double nowMs, double visibleMs) {
        return nowMs + visibleMs * 0.5;
    }

    inline long long displayBarNumber(long long barIndex) {
        return barIndex < 0 ? barIndex : barIndex + 1;
    }

    // Returns the right edge that keeps focalTimeMs at the same screen x while zooming.
    inline double zoomViewEndMs(double oldViewEndMs, double oldVisibleMs, double newVisibleMs, double focalTimeMs) {
        const double fraction = (focalTimeMs - (oldViewEndMs - oldVisibleMs)) / oldVisibleMs;
        return focalTimeMs + (1.0 - fraction) * newVisibleMs;
    }

    inline double clampViewEndMs(double viewEndMs, double visibleMs, double latestEndMs, double originMs) {
        const double minEnd = std::min(latestEndMs,
                                       std::max(originMs, latestEndMs - bufferMs + visibleMs));
        return std::clamp(viewEndMs, minEnd, latestEndMs);
    }

    inline double snapToSixteenthMs(double timeMs, double originMs, double beatMs, double maxOffsetMs) {
        if (beatMs <= 0.0 || maxOffsetMs < 0.0)
            return timeMs;

        const double stepMs = beatMs * 0.25;
        const double snapped = originMs + std::round((timeMs - originMs) / stepMs) * stepMs;
        return std::abs(snapped - timeMs) <= maxOffsetMs ? snapped : timeMs;
    }

    inline double niceTickMs(double visibleMs) {
        static constexpr double steps[] = {
            10.0, 20.0, 50.0, 100.0, 200.0, 250.0, 500.0,
            1000.0, 2000.0, 5000.0, 10000.0, 15000.0, 30000.0, 60000.0
        };

        for (const double step : steps)
            if (visibleMs / step <= 8.0)
                return step;

        return 60000.0;
    }

    inline double nearestBeatOffsetMs(double hitMs, double referenceBeatMs, double periodMs) {
        if (periodMs <= 0.0)
            return 0.0;

        const double beatIndex = std::round((hitMs - referenceBeatMs) / periodMs);
        return hitMs - (referenceBeatMs + beatIndex * periodMs);
    }

    inline std::string serializeLanes(const std::vector<int>& lanes) {
        std::string result;

        for (size_t i = 0; i < lanes.size(); ++i) {
            if (i != 0)
                result += ',';

            result += std::to_string(lanes[i]);
        }

        return result;
    }

    inline std::vector<int> parseLanes(const std::string& text) {
        std::vector<int> result;
        size_t start = 0;

        while (start <= text.size()) {
            size_t comma = text.find(',', start);

            if (comma == std::string::npos)
                comma = text.size();

            size_t begin = start;
            size_t end = comma;

            while (begin < end && (text[begin] == ' ' || text[begin] == '\t'))
                ++begin;

            while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t'))
                --end;

            if (begin < end) {
                bool valid = true;
                int value = 0;

                for (size_t i = begin; i < end; ++i) {
                    const char c = text[i];

                    if (c < '0' || c > '9' || value > 127) {
                        valid = false;
                        break;
                    }

                    value = value * 10 + (c - '0');
                }

                if (valid && value >= 0 && value < 128
                    && std::find(result.begin(), result.end(), value) == result.end())
                    result.push_back(value);
            }

            if (comma == text.size())
                break;

            start = comma + 1;
        }

        return result;
    }

    inline std::string formatSecondsInterval(double deltaMs) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.3f", deltaMs / 1000.0);
        return buffer;
    }

    inline std::string formatNoteInterval(double deltaMs, double beatMs) {
        if (beatMs <= 0.0 || deltaMs <= 0.0)
            return {};

        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.3f", deltaMs / beatMs);
        return buffer;
    }

    enum class TimingMismatchClass {
        Excellent,
        Good,
        Ok,
        Sloppy,
        Missed
    };

    class TimingMismatch {
    public:
        explicit TimingMismatch(double offset)
            : offsetMs(offset) {}

        double mismatchMs() const {
            return offsetMs;
        }

        double magnitudeMs() const {
            return std::abs(offsetMs);
        }

        TimingMismatchClass classification() const {
            const double magnitude = magnitudeMs();
            if (magnitude < 10.0)
                return TimingMismatchClass::Excellent;
            if (magnitude < 25.0)
                return TimingMismatchClass::Good;
            if (magnitude < 40.0)
                return TimingMismatchClass::Ok;
            if (magnitude < 100.0)
                return TimingMismatchClass::Sloppy;
            return TimingMismatchClass::Missed;
        }

        std::uint32_t color() const {
            switch (classification()) {
                case TimingMismatchClass::Excellent: return 0xff4caf50;
                case TimingMismatchClass::Good: return 0xffffe04d;
                case TimingMismatchClass::Ok: return 0xffff9e2e;
                case TimingMismatchClass::Sloppy: return 0xffff4d4d;
                case TimingMismatchClass::Missed: return 0xff4db8ff;
            }
            return 0xffa0a6b0;
        }

        std::string description() const {
            switch (classification()) {
                case TimingMismatchClass::Excellent: return "Excellent";
                case TimingMismatchClass::Good: return "Good";
                case TimingMismatchClass::Ok: return "Ok";
                case TimingMismatchClass::Sloppy: return "Sloppy";
                case TimingMismatchClass::Missed: return "Missed";
            }
            return {};
        }

    private:
        double offsetMs;
    };

    struct TimingStats {
        int count = 0;
        double mean = 0.0;
        double m2 = 0.0;
        double last = 0.0;

        void reset() {
            count = 0;
            mean = 0.0;
            m2 = 0.0;
            last = 0.0;
        }

        void add(double offsetMs) {
            last = offsetMs;
            ++count;
            const double delta = offsetMs - mean;
            mean += delta / count;
            m2 += delta * (offsetMs - mean);
        }

        double jitterMs() const {
            return count > 1 ? std::sqrt(m2 / (count - 1)) : 0.0;
        }
    };

    inline std::string drumName(int note) {
        switch (note) {
            case 35: return "Acoustic Bass Drum";
            case 36: return "Bass Drum 1";
            case 37: return "Side Stick";
            case 38: return "Acoustic Snare";
            case 39: return "Hand Clap";
            case 40: return "Electric Snare";
            case 41: return "Low Floor Tom";
            case 42: return "Closed Hi-Hat";
            case 43: return "High Floor Tom";
            case 44: return "Pedal Hi-Hat";
            case 45: return "Low Tom";
            case 46: return "Open Hi-Hat";
            case 47: return "Low-Mid Tom";
            case 48: return "Hi-Mid Tom";
            case 49: return "Crash Cymbal 1";
            case 50: return "High Tom";
            case 51: return "Ride Cymbal 1";
            case 52: return "Chinese Cymbal";
            case 53: return "Ride Bell";
            case 54: return "Tambourine";
            case 55: return "Splash Cymbal";
            case 56: return "Cowbell";
            case 57: return "Crash Cymbal 2";
            case 59: return "Ride Cymbal 2";
            default: return "Note " + std::to_string(note);
        }
    }

    struct DrumDefinition {
        const char* id;
        const char* name;
        const char* category;
        int defaultNote;
    };

    inline const std::vector<DrumDefinition>& drumCatalog() {
        static const std::vector<DrumDefinition> catalog {
            { "kick", "Kick", "Drums", 36 },
            { "snare.head", "Snare Head", "Drums", 38 },
            { "snare.rim", "Snare Rim", "Drums", 40 },
            { "snare.cross-stick", "Snare Cross Stick", "Drums", 37 },
            { "snare.brush", "Snare Brush", "Drums", 23 },
            { "tom.high", "High Tom", "Drums", 50 },
            { "tom.mid", "Mid Tom", "Drums", 47 },
            { "tom.low", "Low Tom", "Drums", 45 },
            { "tom.floor", "Floor Tom", "Drums", 43 },
            { "hihat.closed.bow", "Hi-Hat Closed Bow", "Hi-Hat", 42 },
            { "hihat.closed.edge", "Hi-Hat Closed Edge", "Hi-Hat", 22 },
            { "hihat.open.bow", "Hi-Hat Open Bow", "Hi-Hat", 46 },
            { "hihat.open.edge", "Hi-Hat Open Edge", "Hi-Hat", 26 },
            { "hihat.pedal", "Hi-Hat Pedal", "Hi-Hat", 44 },
            { "crash1.bow", "Crash 1 Bow", "Cymbals", 49 },
            { "crash1.edge", "Crash 1 Edge", "Cymbals", 55 },
            { "crash1.bell", "Crash 1 Bell", "Cymbals", 54 },
            { "crash2.bow", "Crash 2 Bow", "Cymbals", 57 },
            { "crash2.edge", "Crash 2 Edge", "Cymbals", 52 },
            { "crash2.bell", "Crash 2 Bell", "Cymbals", 56 },
            { "ride.bow", "Ride Bow", "Cymbals", 51 },
            { "ride.edge", "Ride Edge", "Cymbals", 59 },
            { "ride.bell", "Ride Bell", "Cymbals", 53 }
        };
        return catalog;
    }

    inline const DrumDefinition* findCatalogDrum(const std::string& id) {
        for (const auto& definition : drumCatalog())
            if (id == definition.id)
                return &definition;

        return nullptr;
    }

    inline std::string lowercase(std::string text) {
        for (auto& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        return text;
    }

    inline const DrumDefinition* findCatalogDrumByName(const std::string& name) {
        const auto wanted = lowercase(name);

        for (const auto& definition : drumCatalog())
            if (lowercase(definition.name) == wanted)
                return &definition;

        return nullptr;
    }

    inline const DrumDefinition* catalogDrumForNote(int note) {
        for (const auto& definition : drumCatalog())
            if (definition.defaultNote == note)
                return &definition;

        return nullptr;
    }

    struct KitDrum {
        std::string id;
        int note = 36;
        bool enabled = true;

        bool operator==(const KitDrum& other) const {
            return id == other.id && note == other.note && enabled == other.enabled;
        }

        bool operator!=(const KitDrum& other) const {
            return ! (*this == other);
        }
    };

    inline std::string kitDrumName(const KitDrum& drum) {
        if (const auto* definition = findCatalogDrum(drum.id))
            return definition->name;

        static const std::string legacyPrefix = "legacy.";

        if (drum.id.rfind(legacyPrefix, 0) == 0) {
            const auto note = std::atoi(drum.id.c_str() + legacyPrefix.size());

            if (note >= 0 && note < 128)
                return drumName(note);
        }

        return drumName(drum.note);
    }

    inline std::vector<KitDrum> defaultKit() {
        return {
            { "ride.bow", 51 },
            { "hihat.open.bow", 46 },
            { "crash1.bow", 49 },
            { "hihat.pedal", 44 },
            { "tom.high", 50 },
            { "tom.low", 45 },
            { "tom.floor", 43 },
            { "hihat.closed.bow", 42 },
            { "snare.head", 38 },
            { "kick", 36 }
        };
    }

    inline bool kitHasId(const std::vector<KitDrum>& kit, const std::string& id, int exceptIndex = -1) {
        for (size_t i = 0; i < kit.size(); ++i)
            if (static_cast<int>(i) != exceptIndex && kit[i].id == id)
                return true;

        return false;
    }

    inline bool kitHasNote(const std::vector<KitDrum>& kit, int note, int exceptIndex = -1) {
        for (size_t i = 0; i < kit.size(); ++i)
            if (static_cast<int>(i) != exceptIndex && kit[i].note == note)
                return true;

        return false;
    }

    inline std::vector<KitDrum> enabledKit(const std::vector<KitDrum>& kit) {
        std::vector<KitDrum> result;

        for (const auto& drum : kit)
            if (drum.enabled)
                result.push_back(drum);

        return result;
    }

    inline bool migrateKitDrum(KitDrum& drum) {
        static const char* const removedIds[] = {
            "hand-clap", "cowbell", "tambourine", "aux.head", "aux.rim"
        };

        for (const char* removedId : removedIds)
            if (drum.id == removedId)
                return false;

        struct Alias {
            const char* oldId;
            const char* newId;
            int oldDefaultNote;
            int newDefaultNote;
        };

        static const Alias aliases[] = {
            { "tom1.head", "tom.high", 48, 50 },
            { "tom1.rim", "tom.high", 50, 50 },
            { "tom2.head", "tom.low", 45, 45 },
            { "tom2.rim", "tom.mid", 47, 47 },
            { "tom3.head", "tom.floor", 43, 43 },
            { "tom3.rim", "tom.floor", 58, 43 },
            { "floor-tom", "tom.floor", 41, 43 }
        };

        for (const auto& alias : aliases) {
            if (drum.id != alias.oldId)
                continue;

            if (drum.note == alias.oldDefaultNote)
                drum.note = alias.newDefaultNote;

            drum.id = alias.newId;
            break;
        }

        return true;
    }

    inline std::vector<KitDrum> sanitizeKit(const std::vector<KitDrum>& input) {
        std::vector<KitDrum> result;

        for (auto drum : input) {
            if (! migrateKitDrum(drum))
                continue;

            if (drum.id.empty() || drum.note < 0 || drum.note >= 128
                || kitHasId(result, drum.id) || kitHasNote(result, drum.note))
                continue;

            result.push_back(drum);
        }

        return result;
    }

    inline const DrumDefinition* catalogDrumForLaneNote(int note) {
        if (note == 48)
            return findCatalogDrum("tom.high");

        if (note == 47)
            return findCatalogDrum("tom.mid");

        if (note == 41 || note == 58)
            return findCatalogDrum("tom.floor");

        return catalogDrumForNote(note);
    }

    inline std::vector<KitDrum> kitFromLanes(const std::vector<int>& lanes) {
        std::vector<KitDrum> result;

        for (const int note : lanes) {
            if (note < 0 || note >= 128 || kitHasNote(result, note))
                continue;

            if (const auto* definition = catalogDrumForLaneNote(note)) {
                if (kitHasId(result, definition->id))
                    continue;

                result.push_back({ definition->id, note });
            }
            else {
                result.push_back({ "legacy." + std::to_string(note), note });
            }
        }

        return result;
    }

    inline void moveKitDrum(std::vector<KitDrum>& kit, int from, int to) {
        if (from < 0 || to < 0 || from >= static_cast<int>(kit.size())
            || to >= static_cast<int>(kit.size()) || from == to)
            return;

        const KitDrum drum = kit[static_cast<size_t>(from)];
        kit.erase(kit.begin() + from);
        kit.insert(kit.begin() + to, drum);
    }

    inline std::string serializeKit(const std::vector<KitDrum>& kit) {
        std::string result;

        for (size_t i = 0; i < kit.size(); ++i) {
            if (i != 0)
                result += ',';

            result += kit[i].id;
            result += ':';
            result += std::to_string(kit[i].note);
            result += ':';
            result += kit[i].enabled ? '1' : '0';
        }

        return result;
    }

    inline std::string trimCopy(std::string text) {
        while (! text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
            text.erase(text.begin());

        while (! text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
            text.pop_back();

        return text;
    }

    inline bool parseNoteNumber(const std::string& text, int& result) {
        if (text.empty())
            return false;

        int value = 0;

        for (const char c : text) {
            if (c < '0' || c > '9')
                return false;

            value = value * 10 + (c - '0');

            if (value >= 128)
                return false;
        }

        result = value;
        return true;
    }

    inline bool parseKit(const std::string& text, std::vector<KitDrum>& result) {
        result.clear();

        if (text.empty())
            return true;

        size_t start = 0;

        while (start <= text.size()) {
            size_t comma = text.find(',', start);

            if (comma == std::string::npos)
                comma = text.size();

            const auto token = text.substr(start, comma - start);
            const size_t firstColon = token.find(':');

            if (firstColon != std::string::npos) {
                const size_t secondColon = token.find(':', firstColon + 1);
                const auto id = trimCopy(token.substr(0, firstColon));
                const auto noteText = trimCopy(token.substr(
                    firstColon + 1,
                    secondColon == std::string::npos ? std::string::npos
                                                     : secondColon - firstColon - 1));
                const auto enabledText = secondColon == std::string::npos
                                             ? std::string()
                                             : trimCopy(token.substr(secondColon + 1));
                int note = 0;
                bool validEnabled = enabledText.empty() || enabledText == "0" || enabledText == "1";

                if (! id.empty() && parseNoteNumber(noteText, note) && validEnabled) {
                    const bool enabled = enabledText != "0";

                    if (! kitHasId(result, id) && ! kitHasNote(result, note))
                        result.push_back({ id, note, enabled });
                }
            }

            if (comma == text.size())
                break;

            start = comma + 1;
        }

        return ! result.empty();
    }

    // Pure beat timing: advance() once per sample, returns the beat index that fires.
    struct BeatScheduler {
        double bpm = 120.0;
        double sampleRate = 44100.0;
        double samplesToNextBeat = 0.0;
        int nextBeat = 0;
        int beatsPerBar = drumkick::beatsPerBar;

        void reset() {
            samplesToNextBeat = 0.0;
            nextBeat = 0;
        }

        int advance() {
            if (samplesToNextBeat <= 0.0) {
                const int fired = nextBeat;
                nextBeat = (nextBeat + 1) % (beatsPerBar > 0 ? beatsPerBar : 1);
                samplesToNextBeat += samplesPerBeat(bpm, sampleRate) - 1.0;
                return fired;
            }

            samplesToNextBeat -= 1.0;
            return -1;
        }
    };

    struct StepScheduler {
        double sampleRate = 44100.0;
        double samplesToNextStep = 0.0;
        int nextStep = 0;

        void reset() {
            samplesToNextStep = 0.0;
            nextStep = 0;
        }

        int advance(double bpm, int loopSteps = patternStepsPerBar) {
            if (loopSteps <= 0)
                loopSteps = patternStepsPerBar;

            if (samplesToNextStep <= 0.0) {
                if (nextStep >= loopSteps)
                    nextStep %= loopSteps;

                const int fired = nextStep;
                nextStep = (nextStep + 1) % loopSteps;
                samplesToNextStep += samplesPerBeat(bpm, sampleRate) * 0.25 - 1.0;
                return fired;
            }

            samplesToNextStep -= 1.0;
            return -1;
        }
    };
}
