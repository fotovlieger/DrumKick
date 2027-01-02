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
    inline constexpr int patternStepsPerBeat = 12;
    inline constexpr int patternStepsPerBar = beatsPerBar * patternStepsPerBeat;

    struct PatternHit {
        int note;
        int step;
    };

    struct PatternGridChoice {
        const char* label;
        int quantum;
    };

    inline constexpr std::array<PatternGridChoice, 6> patternGridChoices {{
        { "1/4", 12 },
        { "1/4T", 8 },
        { "1/8", 6 },
        { "1/8T", 4 },
        { "1/16", 3 },
        { "1/16T", 2 }
    }};
    inline constexpr int defaultPatternGridQuantum = 3;

    inline int patternStepScaleForVersion(int version) {
        return version == 1 ? 3 : 1;
    }

    inline bool isPatternGridQuantum(int quantum) {
        return std::any_of(patternGridChoices.begin(), patternGridChoices.end(),
                           [quantum](const PatternGridChoice& choice) {
                               return choice.quantum == quantum;
                           });
    }

    inline int normalizePatternGridQuantum(int quantum) {
        return isPatternGridQuantum(quantum) ? quantum : defaultPatternGridQuantum;
    }

    inline const char* patternGridLabel(int quantum) {
        for (const auto& choice : patternGridChoices)
            if (choice.quantum == quantum)
                return choice.label;

        return "1/16";
    }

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

    inline MetronomeMode normalizeMetronomeMode(int value) {
        if (value < static_cast<int>(MetronomeMode::Off)
            || value > static_cast<int>(MetronomeMode::Pattern))
            return MetronomeMode::Off;

        return static_cast<MetronomeMode>(value);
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
        // Pattern length rounded up to whole bars, so the click cycle and visual
        // overlay wrap cleanly. An empty pattern still loops one bar.
        if (stepsPerBar <= 0)
            return patternStepsPerBar;

        if (maxStep < 0)
            return stepsPerBar;

        return ((maxStep / stepsPerBar) + 1) * stepsPerBar;
    }

    inline double patternLoopDurationMs(const std::vector<PatternHit>& hits, double beatMs,
                                        int beatsPerBar) {
        if (beatMs <= 0.0)
            return 0.0;

        int maxStep = -1;

        for (const auto& hit : hits) {
            if (hit.note < 0 || hit.note >= 128 || hit.step < 0)
                continue;

            maxStep = std::max(maxStep, hit.step);
        }

        if (maxStep < 0)
            return 0.0;

        const int stepsPerBar = std::max(1, beatsPerBar) * patternStepsPerBeat;
        return static_cast<double>(patternLoopSteps(maxStep, stepsPerBar))
               * beatMs / static_cast<double>(patternStepsPerBeat);
    }

    struct MidiHit {
        int note = 0;
        double timeMs = 0.0;
    };

    struct PatternEvent {
        int note = 0;
        double timeMs = 0.0;
    };

    inline double centeredConsistencyMs(double sumSquares, double mean, int count) {
        if (count <= 0)
            return 0.0;

        const double variance = sumSquares / static_cast<double>(count) - mean * mean;
        return std::sqrt(std::max(0.0, variance));
    }

    struct BarPatternStats {
        long long barIndex = 0;
        int matched = 0;
        int missed = 0;
        int extra = 0;
        double minErrorMs = 0.0;
        double maxErrorMs = 0.0;
        double meanErrorMs = 0.0;
        double rmsErrorMs = 0.0;
        double consistencyMs = 0.0;
    };

    inline constexpr double patternMatchWindowMs = 100.0;

    struct PatternEventKey {
        long long loopIndex = 0;
        int hitIndex = 0;

        bool operator==(const PatternEventKey& other) const {
            return loopIndex == other.loopIndex && hitIndex == other.hitIndex;
        }
    };

    inline bool findNearestPatternEvent(
        const std::vector<PatternHit>& patternHits, int note, double hitMs,
        double originMs, double beatMs, int beatsPerBar,
        const std::vector<PatternEventKey>& usedKeys,
        PatternEventKey& bestKey, double& errorMsOut, double& eventTimeMsOut,
        double maxErrorMs = patternMatchWindowMs) {
        if (patternHits.empty() || beatMs <= 0.0 || beatsPerBar <= 0)
            return false;

        int maxStep = -1;

        for (const auto& hit : patternHits)
            if (hit.note >= 0 && hit.note < 128 && hit.step >= 0)
                maxStep = std::max(maxStep, hit.step);

        if (maxStep < 0)
            return false;

        const int stepsPerBar = std::max(1, beatsPerBar) * patternStepsPerBeat;
        const int loopSteps = patternLoopSteps(maxStep, stepsPerBar);
        const double stepMs = beatMs / static_cast<double>(patternStepsPerBeat);
        const double loopMs = static_cast<double>(loopSteps) * stepMs;

        if (loopMs <= 0.0)
            return false;

        const long long centerLoop = static_cast<long long>(
            std::floor((hitMs - originMs) / loopMs));
        bool found = false;
        double bestAbs = maxErrorMs + 1.0;

        for (long long loop = centerLoop - 1; loop <= centerLoop + 1; ++loop) {
            if (loop < 0)
                continue;

            for (int i = 0; i < static_cast<int>(patternHits.size()); ++i) {
                const auto& event = patternHits[static_cast<size_t>(i)];

                if (event.note != note || event.note < 0 || event.note >= 128
                    || event.step < 0)
                    continue;

                const PatternEventKey key { loop, i };

                if (std::find(usedKeys.begin(), usedKeys.end(), key) != usedKeys.end())
                    continue;

                const double eventTime = originMs
                                         + static_cast<double>(loop * loopSteps + event.step)
                                               * stepMs;
                const double errorMs = hitMs - eventTime;
                const double absError = std::abs(errorMs);

                if (absError <= maxErrorMs && absError < bestAbs) {
                    bestAbs = absError;
                    bestKey = key;
                    errorMsOut = errorMs;
                    eventTimeMsOut = eventTime;
                    found = true;
                }
            }
        }

        return found;
    }

    inline std::vector<BarPatternStats> computeBarPatternStats(
        const std::vector<MidiHit>& hits, const std::vector<PatternEvent>& events,
        double originMs, double beatMs, int beatsPerBar, double lastNoteTimeMs,
        long long firstBar, long long lastBar, double maxErrorMs = patternMatchWindowMs) {
        std::vector<BarPatternStats> result;

        if (hits.empty() || events.empty() || lastBar < firstBar
            || beatMs <= 0.0 || beatsPerBar <= 0)
            return result;

        const double barMs = beatMs * static_cast<double>(beatsPerBar);
        const size_t barCount = static_cast<size_t>(lastBar - firstBar + 1);
        result.resize(barCount);

        for (size_t i = 0; i < barCount; ++i)
            result[i].barIndex = firstBar + static_cast<long long>(i);

        std::array<std::vector<double>, 128> hitTimes;
        std::array<std::vector<double>, 128> eventTimes;

        for (const auto& hit : hits)
            if (hit.note >= 0 && hit.note < 128)
                hitTimes[static_cast<size_t>(hit.note)].push_back(hit.timeMs);

        for (const auto& event : events)
            if (event.note >= 0 && event.note < 128)
                eventTimes[static_cast<size_t>(event.note)].push_back(event.timeMs);

        for (size_t note = 0; note < 128; ++note) {
            std::sort(hitTimes[note].begin(), hitTimes[note].end());
            std::sort(eventTimes[note].begin(), eventTimes[note].end());
        }

        struct Accumulator {
            int matched = 0;
            int missed = 0;
            int extra = 0;
            double mean = 0.0;
            double sumSquares = 0.0;
            double minError = 0.0;
            double maxError = 0.0;

            void addError(double errorMs) {
                if (matched == 0) {
                    minError = errorMs;
                    maxError = errorMs;
                }
                else {
                    minError = std::min(minError, errorMs);
                    maxError = std::max(maxError, errorMs);
                }

                ++matched;
                const double delta = errorMs - mean;
                mean += delta / matched;
                sumSquares += errorMs * errorMs;
            }
        };

        std::vector<Accumulator> accumulators(barCount);
        const auto barOf = [&](double timeMs) {
            return static_cast<long long>(std::floor((timeMs - originMs) / barMs));
        };
        const auto inRange = [&](long long bar) {
            return bar >= firstBar && bar <= lastBar;
        };

        for (size_t note = 0; note < 128; ++note) {
            const auto& hs = hitTimes[note];
            const auto& es = eventTimes[note];
            std::vector<char> used(es.size(), 0);

            for (const double hitMs : hs) {
                const auto lower = std::lower_bound(es.begin(), es.end(), hitMs);
                const size_t right = static_cast<size_t>(lower - es.begin());
                size_t best = es.size();
                double bestDiff = maxErrorMs + 1.0;

                for (size_t j = right; j < es.size() && es[j] <= hitMs + maxErrorMs; ++j) {
                    const double diff = es[j] - hitMs;

                    if (diff >= bestDiff)
                        break;

                    if (! used[j] && diff < bestDiff) {
                        best = j;
                        bestDiff = diff;
                    }
                }

                for (size_t j = right; j-- > 0 && es[j] >= hitMs - maxErrorMs;) {
                    if (used[j])
                        continue;

                    const double diff = hitMs - es[j];

                    if (diff >= bestDiff)
                        break;

                    best = j;
                    bestDiff = diff;
                }

                if (best < es.size()) {
                    used[best] = 1;
                    const long long bar = barOf(es[best]);

                    if (inRange(bar))
                        accumulators[static_cast<size_t>(bar - firstBar)].addError(
                            hitMs - es[best]);
                }
                else {
                    const long long bar = barOf(hitMs);

                    if (inRange(bar))
                        ++accumulators[static_cast<size_t>(bar - firstBar)].extra;
                }
            }

            for (size_t j = 0; j < es.size(); ++j) {
                if (used[j] || es[j] > lastNoteTimeMs)
                    continue;

                const long long bar = barOf(es[j]);

                if (inRange(bar))
                    ++accumulators[static_cast<size_t>(bar - firstBar)].missed;
            }
        }

        for (size_t i = 0; i < barCount; ++i) {
            const auto& accumulator = accumulators[i];
            auto& stats = result[i];
            stats.matched = accumulator.matched;
            stats.missed = accumulator.missed;
            stats.extra = accumulator.extra;
            stats.minErrorMs = accumulator.minError;
            stats.maxErrorMs = accumulator.maxError;
            stats.meanErrorMs = accumulator.mean;
            stats.rmsErrorMs = accumulator.matched > 0
                                   ? std::sqrt(accumulator.sumSquares
                                               / static_cast<double>(accumulator.matched))
                                   : 0.0;
            stats.consistencyMs = centeredConsistencyMs(accumulator.sumSquares,
                                                        accumulator.mean,
                                                        accumulator.matched);
        }

        return result;
    }

    inline BarPatternStats aggregateBarPatternStats(
        const std::vector<BarPatternStats>& bars) {
        BarPatternStats total;
        double combinedMean = 0.0;
        double combinedSumSquares = 0.0;
        int combinedCount = 0;

        for (const auto& stats : bars) {
            total.missed += stats.missed;
            total.extra += stats.extra;

            if (stats.matched <= 0)
                continue;

            if (combinedCount == 0) {
                total.minErrorMs = stats.minErrorMs;
                total.maxErrorMs = stats.maxErrorMs;
            }
            else {
                total.minErrorMs = std::min(total.minErrorMs, stats.minErrorMs);
                total.maxErrorMs = std::max(total.maxErrorMs, stats.maxErrorMs);
            }

            const double n = static_cast<double>(stats.matched);
            const double delta = stats.meanErrorMs - combinedMean;
            const double newCount = static_cast<double>(combinedCount) + n;
            combinedMean += delta * n / newCount;
            combinedSumSquares += stats.rmsErrorMs * stats.rmsErrorMs * n;
            combinedCount += stats.matched;
        }

        total.matched = combinedCount;
        total.meanErrorMs = combinedMean;
        total.rmsErrorMs = combinedCount > 0
                               ? std::sqrt(combinedSumSquares
                                           / static_cast<double>(combinedCount))
                               : 0.0;
        total.consistencyMs = centeredConsistencyMs(combinedSumSquares, combinedMean,
                                                    combinedCount);
        return total;
    }

    inline constexpr int midiHitQueueCapacity = 4096;

    class MidiServiceClock {
    public:
        double estimateEventMs(double receiptMs, double serviceMs) {
            if (! std::isfinite(receiptMs) || ! std::isfinite(serviceMs) || serviceMs <= 0.0)
                return receiptMs;

            const double diff = receiptMs - serviceMs;

            if (! std::isfinite(diff))
                return receiptMs;

            offsets[static_cast<size_t>(writeIndex)] = diff;
            writeIndex = (writeIndex + 1) % capacity;

            if (count < capacity)
                ++count;

            double minOffset = offsets[0];

            for (int i = 1; i < count; ++i)
                minOffset = std::min(minOffset, offsets[static_cast<size_t>(i)]);

            const double eventMs = serviceMs + minOffset;

            if (receiptMs - eventMs > 1000.0) {
                offsets[0] = diff;
                count = 1;
                writeIndex = 1;
                return receiptMs;
            }

            return std::min(eventMs, receiptMs);
        }

    private:
        static constexpr int capacity = 64;
        std::array<double, static_cast<size_t>(capacity)> offsets {};
        int count = 0;
        int writeIndex = 0;
    };

    class MidiHitQueue {
    public:
        void push(int note, double timeMs) {
            if (note < 0 || note >= 128)
                return;

            const std::lock_guard<std::mutex> lock(mutex);

            // Ring buffer: when full, advance head to drop the oldest hit, then
            // write the new one at the computed tail slot (which is that freed slot).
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

    inline double patternStepToTimeMs(int step, double originMs, double beatMs) {
        return originMs
               + static_cast<double>(step) * beatMs / static_cast<double>(patternStepsPerBeat);
    }

    inline int patternStepAtTimeMs(double timeMs, double originMs, double beatMs) {
        if (beatMs <= 0.0)
            return 0;

        const double stepMs = beatMs / static_cast<double>(patternStepsPerBeat);
        const double position = (timeMs - originMs) / stepMs;
        return std::max(0, static_cast<int>(std::lround(position)));
    }

    inline int patternSnapStep(int step, int gridQuantum) {
        if (gridQuantum <= 0)
            return step;

        return ((step + gridQuantum / 2) / gridQuantum) * gridQuantum;
    }

    inline double clampBpm(double bpm) {
        return std::clamp(bpm, 20.0, 400.0);
    }

    inline double compensatedOutputLatencyMs(double reportedLatencyMs, double trimMs) {
        return std::clamp(reportedLatencyMs + trimMs, 0.0, 1000.0);
    }

    inline double samplesPerBeat(double bpm, double sampleRate) {
        return 60.0 / clampBpm(bpm) * sampleRate;
    }

    // Maps a hit at hitMs onto a rolling graph whose right edge is nowMs.
    // Left of the window means older; the newest event lands at the right edge.
    inline float timeToX(double hitMs, double nowMs, double windowMs, float graphX, float graphW) {
        const double age = nowMs - hitMs;
        return graphX + graphW - static_cast<float>(age / windowMs * graphW);
    }

    inline double clampVisibleMs(double visibleMs) {
        return std::clamp(visibleMs, minVisibleMs, maxVisibleMs);
    }

    inline double cursorViewEndMs(double cursorMs, double visibleMs) {
        return cursorMs + visibleMs * (2.0 / 3.0);
    }

    inline double visibleMsToFitFromCursor(double spanMs) {
        return spanMs * 1.5;
    }

    inline long long displayBarNumber(long long barIndex) {
        return barIndex < 0 ? barIndex : barIndex + 1;
    }

    // Returns the right edge that keeps focalTimeMs at the same screen x while zooming.
    inline double zoomViewEndMs(double oldViewEndMs, double oldVisibleMs, double newVisibleMs, double focalTimeMs) {
        const double fraction = (focalTimeMs - (oldViewEndMs - oldVisibleMs)) / oldVisibleMs;
        return focalTimeMs + (1.0 - fraction) * newVisibleMs;
    }

    // Keeps the visible window inside the last bufferMs of history (so older
    // events can still be panned back to) but never past the newest sample or
    // before the take origin.
    inline double clampViewEndMs(double viewEndMs, double visibleMs, double latestEndMs, double originMs) {
        const double minEnd = std::min(latestEndMs,
                                       std::max(originMs, latestEndMs - bufferMs + visibleMs));
        return std::clamp(viewEndMs, minEnd, latestEndMs);
    }

    inline double snapToPatternGridMs(double timeMs, double originMs, double beatMs,
                                      int gridQuantum, double maxOffsetMs) {
        // Only snap when the nearest grid line is within maxOffsetMs;
        // otherwise keep the free time so deliberate off-grid markers survive.
        if (beatMs <= 0.0 || gridQuantum <= 0 || maxOffsetMs < 0.0)
            return timeMs;

        const double gridMs = beatMs * static_cast<double>(gridQuantum)
                              / static_cast<double>(patternStepsPerBeat);
        const double snapped = originMs + std::round((timeMs - originMs) / gridMs) * gridMs;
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
        // Signed distance to the closest beat: negative = early, positive = late.
        if (periodMs <= 0.0)
            return 0.0;

        const double beatIndex = std::round((hitMs - referenceBeatMs) / periodMs);
        return hitMs - (referenceBeatMs + beatIndex * periodMs);
    }

    enum class TimingErrorClass {
        Perfect,
        Good,
        Ok,
        Bad,
        Missed
    };

    inline TimingErrorClass timingErrorClass(double diffMs) {
        const double absDiff = std::abs(diffMs);

        if (absDiff < 12.0)
            return TimingErrorClass::Perfect;

        if (absDiff < 25.0)
            return TimingErrorClass::Good;

        if (absDiff < 40.0)
            return TimingErrorClass::Ok;

        if (absDiff <= 100.0)
            return TimingErrorClass::Bad;

        return TimingErrorClass::Missed;
    }

    inline float timingErrorBarHeight(double diffMs, float laneHeight) {
        const float scaled = static_cast<float>(std::abs(diffMs) / 100.0) * laneHeight;
        return std::min(scaled, laneHeight * 0.7f);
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

    inline constexpr double liveTimingWindowMs = 5000.0;

    struct TimingSummary {
        int count = 0;
        double mean = 0.0;
        double consistencyMs = 0.0;
        double last = 0.0;
    };

    struct TimingStats {
        struct Sample {
            double timeMs = 0.0;
            double errorMs = 0.0;
        };

        std::vector<Sample> samples;
        int count = 0;
        double mean = 0.0;
        double sumSquares = 0.0;
        double consistencyMs = 0.0;
        double last = 0.0;

        void reset() {
            samples.clear();
            count = 0;
            mean = 0.0;
            sumSquares = 0.0;
            consistencyMs = 0.0;
            last = 0.0;
        }

        void recompute() {
            count = static_cast<int>(samples.size());
            sumSquares = 0.0;
            double totalError = 0.0;

            for (const auto& sample : samples) {
                totalError += sample.errorMs;
                sumSquares += sample.errorMs * sample.errorMs;
            }

            if (count > 0) {
                mean = totalError / static_cast<double>(count);
                consistencyMs = centeredConsistencyMs(sumSquares, mean, count);
                last = samples.back().errorMs;
            }
            else {
                mean = 0.0;
                consistencyMs = 0.0;
                last = 0.0;
            }
        }

        void add(double offsetMs, double timestampMs) {
            samples.push_back({ timestampMs, offsetMs });
            ++count;
            const double delta = offsetMs - mean;
            mean += delta / static_cast<double>(count);
            sumSquares += offsetMs * offsetMs;
            consistencyMs = centeredConsistencyMs(sumSquares, mean, count);
            last = offsetMs;
        }

        void prune(double nowMs, double windowMs = liveTimingWindowMs) {
            const double cutoff = nowMs - windowMs;
            const auto oldSize = samples.size();
            samples.erase(std::remove_if(samples.begin(), samples.end(),
                                         [cutoff](const Sample& sample) {
                                             return sample.timeMs < cutoff;
                                         }),
                          samples.end());

            if (samples.size() != oldSize)
                recompute();
        }

        double rmsErrorMs() const {
            return count > 0 ? std::sqrt(sumSquares / static_cast<double>(count)) : 0.0;
        }

        TimingSummary summary() const {
            return { count, mean, consistencyMs, last };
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
        // Returns false for drums removed from the catalog (dropped by
        // sanitizeKit); otherwise rewrites legacy ids and only remaps the note
        // when it still holds the old default (preserving user MIDI-learn edits).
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
        // Comma-separated "id:note[:enabled]" tokens; malformed tokens and
        // duplicate ids/notes are skipped rather than rejecting the whole string.
        // Returns false only when non-empty input yields no valid drums.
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
    // The fractional countdown carries over, so non-integer samples-per-beat at
    // arbitrary BPM/rate stay accurate; "- 1.0" accounts for the current sample.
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
                // Loop length can change when the pattern is edited; fold the
                // current position into the new loop before firing.
                if (nextStep >= loopSteps)
                    nextStep %= loopSteps;

                const int fired = nextStep;
                nextStep = (nextStep + 1) % loopSteps;
                samplesToNextStep += samplesPerBeat(bpm, sampleRate)
                                     / static_cast<double>(patternStepsPerBeat) - 1.0;
                return fired;
            }

            samplesToNextStep -= 1.0;
            return -1;
        }
    };
}
