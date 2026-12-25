#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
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

    // Returns the right edge that keeps focalTimeMs at the same screen x while zooming.
    inline double zoomViewEndMs(double oldViewEndMs, double oldVisibleMs, double newVisibleMs, double focalTimeMs) {
        const double fraction = (focalTimeMs - (oldViewEndMs - oldVisibleMs)) / oldVisibleMs;
        return focalTimeMs + (1.0 - fraction) * newVisibleMs;
    }

    inline double clampViewEndMs(double viewEndMs, double visibleMs, double latestEndMs) {
        const double minEnd = latestEndMs - bufferMs + visibleMs;
        return std::clamp(viewEndMs, minEnd, latestEndMs);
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
}
