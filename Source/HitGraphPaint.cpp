// HitGraph painting and tap-to-marker interaction.
#include "HitGraph.h"

#include "UiComponents.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {
    void drawPatternBarStats(juce::Graphics& g, const juce::Rectangle<float>& geometry,
                             double viewEndMs, double visibleMs, double originMs, double beatMs,
                             int beatsPerBar, const std::vector<drumkick::PatternHit>& patternHits,
                             const std::array<int, 128>& rowForNote,
                             const std::vector<drumkick::MidiHit>& allHits, double lastHitTimeMs) {
        if (patternHits.empty() || allHits.empty() || beatMs <= 0.0 || beatsPerBar <= 0)
            return;

        const double barMs = beatMs * static_cast<double>(beatsPerBar);
        const double leftTime = viewEndMs - visibleMs;
        const double rightTime = viewEndMs;
        const long long firstVisibleBar = juce::jmax(
            0LL, static_cast<long long>(std::floor((leftTime - originMs) / barMs)));
        const long long lastVisibleBar = static_cast<long long>(
            std::floor((rightTime - originMs) / barMs));

        if (lastVisibleBar < firstVisibleBar || lastVisibleBar - firstVisibleBar > 500)
            return;

        int maxStep = -1;

        for (const auto& hit : patternHits)
            if (hit.note >= 0 && hit.note < 128 && hit.step >= 0)
                maxStep = juce::jmax(maxStep, hit.step);

        if (maxStep < 0)
            return;

        const int stepsPerBar = juce::jmax(1, beatsPerBar) * drumkick::patternStepsPerBeat;
        const int loopSteps = drumkick::patternLoopSteps(maxStep, stepsPerBar);
        const int loopBars = juce::jmax(1, loopSteps / stepsPerBar);
        const double stepMs = beatMs / static_cast<double>(drumkick::patternStepsPerBeat);
        const auto appendEventsForBar = [&](long long bar,
                                            std::vector<drumkick::PatternEvent>& events) {
            const long long barStepStart = bar * stepsPerBar;
            const long long loopStepStart = (barStepStart / loopSteps) * loopSteps;
            const long long inLoopStart = barStepStart - loopStepStart;

            for (const auto& hit : patternHits) {
                if (hit.note < 0 || hit.note >= 128 || hit.step < 0
                    || rowForNote[static_cast<size_t>(hit.note)] < 0)
                    continue;

                const long long relStep = static_cast<long long>(hit.step) - inLoopStart;

                if (relStep < 0 || relStep >= stepsPerBar)
                    continue;

                const double timeMs = originMs
                                      + static_cast<double>(barStepStart + relStep) * stepMs;
                events.push_back({ hit.note, timeMs });
            }
        };

        std::vector<drumkick::PatternEvent> visibleEvents;

        for (long long bar = juce::jmax(0LL, firstVisibleBar - 1);
             bar <= lastVisibleBar + 1; ++bar)
            appendEventsForBar(bar, visibleEvents);

        if (visibleEvents.empty())
            return;

        std::vector<drumkick::MidiHit> hits;
        hits.reserve(allHits.size());

        for (const auto& hit : allHits)
            if (hit.note >= 0 && hit.note < 128
                && rowForNote[static_cast<size_t>(hit.note)] >= 0)
                hits.push_back(hit);

        if (hits.empty())
            return;

        const auto stats = drumkick::computeBarPatternStats(
            hits, visibleEvents, originMs, beatMs, beatsPerBar, lastHitTimeMs,
            firstVisibleBar, lastVisibleBar);

        const juce::Font font { juce::FontOptions(15.5f) };
        constexpr float lineHeight = 19.0f;
        constexpr float padding = 8.0f;
        constexpr float margin = 6.0f;
        constexpr float boxGap = 4.0f;

        struct StatsBox {
            std::array<juce::String, 3> lines;
            float width = 0.0f;
            float height = 0.0f;
            float textWidth = 0.0f;
        };

        const auto makeBox = [&](const drumkick::BarPatternStats& barStats) {
            StatsBox box;

            if (barStats.matched > 0) {
                box.lines[0] = juce::String::formatted("min %+d  max %+d ms",
                                                       juce::roundToInt(barStats.minErrorMs),
                                                       juce::roundToInt(barStats.maxErrorMs));
                box.lines[1] = juce::String::formatted("cons %d  mean %+d ms",
                                                       juce::roundToInt(barStats.consistencyMs),
                                                       juce::roundToInt(barStats.meanErrorMs));
            }
            else {
                box.lines[0] = "min --  max -- ms";
                box.lines[1] = "cons --  mean -- ms";
            }

            box.lines[2] = juce::String::formatted("missed %d  extra %d",
                                                   barStats.missed, barStats.extra);
            box.textWidth = juce::jmax(
                juce::GlyphArrangement::getStringWidth(font, box.lines[0]),
                juce::jmax(juce::GlyphArrangement::getStringWidth(font, box.lines[1]),
                           juce::GlyphArrangement::getStringWidth(font, box.lines[2])));
            box.width = box.textWidth + 2.0f * padding;
            box.height = 3.0f * lineHeight + 2.0f * padding;
            return box;
        };

        const auto drawBox = [&](const StatsBox& box, float boxX, float boxY) {
            const juce::Rectangle<float> frame(boxX, boxY, box.width, box.height);
            g.setColour(juce::Colour(0xb015171c));
            g.fillRoundedRectangle(frame, 5.0f);
            g.setColour(juce::Colour(0xa05f6b82));
            g.drawRoundedRectangle(frame, 5.0f, 1.0f);

            g.setFont(font);
            g.setColour(juce::Colour(0xffe6eaf0));
            const int textX = juce::roundToInt(boxX + padding);
            const int textY = juce::roundToInt(boxY + padding);
            const int textW = juce::jmax(1, juce::roundToInt(box.textWidth) + 1);
            const int lineH = juce::roundToInt(lineHeight);

            for (size_t i = 0; i < box.lines.size(); ++i)
                g.drawText(box.lines[i], textX, textY + static_cast<int>(i) * lineH,
                           textW, lineH, juce::Justification::centredLeft);
        };

        struct RepetitionSummary {
            long long firstBar = 0;
            long long lastBar = 0;
            drumkick::BarPatternStats stats;
            float barOverlayBottom = -1.0f;
        };

        std::vector<RepetitionSummary> summaries;
        const long long firstRep = firstVisibleBar / loopBars;
        const long long lastRep = lastVisibleBar / loopBars;

        if (lastRep - firstRep <= 500) {
            for (long long rep = firstRep; rep <= lastRep; ++rep) {
                const long long summaryBar = (rep + 1) * loopBars - 1;

                if (summaryBar < firstVisibleBar || summaryBar > lastVisibleBar)
                    continue;

                const long long repFirstBar = rep * loopBars;
                const long long repLastBar = (rep + 1) * loopBars - 1;
                const double repStartTime = originMs
                                            + static_cast<double>(repFirstBar) * barMs;
                const double repEndTime = repStartTime
                                          + static_cast<double>(loopBars) * barMs;

                if (repEndTime <= leftTime || repEndTime > rightTime)
                    continue;

                std::vector<drumkick::PatternEvent> repEvents;

                for (long long bar = repFirstBar; bar <= repLastBar; ++bar)
                    appendEventsForBar(bar, repEvents);

                if (repEvents.empty())
                    continue;

                std::vector<drumkick::MidiHit> repHits;

                for (const auto& hit : hits)
                    if (hit.timeMs >= repStartTime && hit.timeMs < repEndTime)
                        repHits.push_back(hit);

                const auto repBars = drumkick::computeBarPatternStats(
                    repHits, repEvents, originMs, beatMs, beatsPerBar, lastHitTimeMs,
                    repFirstBar, repLastBar);
                const auto repStats = drumkick::aggregateBarPatternStats(repBars);

                if (repStats.matched + repStats.missed + repStats.extra == 0)
                    continue;

                summaries.push_back({ repFirstBar, repLastBar, repStats, -1.0f });
            }
        }

        for (const auto& barStats : stats) {
            if (barStats.matched + barStats.missed + barStats.extra == 0)
                continue;

            const double barStart = originMs + static_cast<double>(barStats.barIndex) * barMs;
            const double barEnd = barStart + barMs;

            if (barStart < leftTime || barEnd > rightTime)
                continue;

            const float barX1 = drumkick::timeToX(barStart, viewEndMs, visibleMs,
                                                  geometry.getX(), geometry.getWidth());
            const float barX2 = drumkick::timeToX(barEnd, viewEndMs, visibleMs,
                                                  geometry.getX(), geometry.getWidth());
            const auto box = makeBox(barStats);
            const float boxX = barX2 - box.width - margin;
            const float boxY = geometry.getY() + margin;

            if (boxX < barX1 + margin || boxY + box.height > geometry.getBottom())
                continue;

            drawBox(box, boxX, boxY);

            for (auto& summary : summaries)
                if (summary.lastBar == barStats.barIndex)
                    summary.barOverlayBottom = boxY + box.height;
        }

        for (const auto& summary : summaries) {
            const double patternStart = originMs
                                        + static_cast<double>(summary.firstBar) * barMs;
            const double patternEnd = originMs
                                      + static_cast<double>(summary.lastBar + 1) * barMs;

            if (patternEnd < leftTime || patternEnd > rightTime)
                continue;

            const double visiblePatternStart = juce::jmax(patternStart, leftTime);
            const float patternX1 = drumkick::timeToX(visiblePatternStart, viewEndMs, visibleMs,
                                                      geometry.getX(), geometry.getWidth());
            const float patternX2 = drumkick::timeToX(patternEnd, viewEndMs, visibleMs,
                                                      geometry.getX(), geometry.getWidth());
            const auto box = makeBox(summary.stats);
            const float boxX = patternX2 - box.width - margin;
            const float boxY = summary.barOverlayBottom >= 0.0f
                                   ? summary.barOverlayBottom + boxGap
                                   : geometry.getY() + margin;

            if (boxX < patternX1 + margin || boxY + box.height > geometry.getBottom())
                continue;

            drawBox(box, boxX, boxY);
        }
    }

    juce::Colour timingSeverityColour(double errorMs) {
        switch (drumkick::timingErrorClass(errorMs)) {
            case drumkick::TimingErrorClass::Perfect:
                return juce::Colour(0xff35d07f);
            case drumkick::TimingErrorClass::Good:
                return juce::Colour(0xffc6e84a);
            case drumkick::TimingErrorClass::Ok:
                return juce::Colour(0xffffc857);
            case drumkick::TimingErrorClass::Bad:
            case drumkick::TimingErrorClass::Missed:
                return juce::Colour(0xffff4d4f);
        }

        return juce::Colour(0xffff4d4f);
    }

    void drawLiveTimingBars(juce::Graphics& g, const juce::Rectangle<float>& geometry,
                            float cursorX, const drumkick::TimingSummary& stats) {
        if (stats.count <= 0 || geometry.getWidth() <= 0.0f)
            return;

        const float scale = geometry.getWidth() / 800.0f;
        const float consistencyClamped = static_cast<float>(juce::jlimit(0.0, 100.0, stats.consistencyMs));
        const float meanClamped = static_cast<float>(juce::jlimit(-100.0, 100.0, stats.mean));
        const float consistencyWidth = consistencyClamped * scale;
        const float meanWidth = std::abs(meanClamped) * scale;
        const float barHeight = 9.0f;
        const float labelHeight = 22.0f;
        const float rowGap = 9.0f;
        const float top = geometry.getY() + 9.0f;
        const float consistencyLabelY = top;
        const float consistencyBarY = consistencyLabelY + labelHeight;
        const float meanLabelY = consistencyBarY + barHeight + rowGap;
        const float meanBarY = meanLabelY + labelHeight;
        const auto consistencyColour = timingSeverityColour(stats.consistencyMs);
        const auto meanColour = timingSeverityColour(stats.mean);
        const juce::Font font { juce::FontOptions(18.0f) };
        const auto drawLabel = [&](const juce::String& text, float centreX, float y,
                                   juce::Colour colour) {
            const float textW = juce::GlyphArrangement::getStringWidth(font, text) + 12.0f;
            const float left = juce::jlimit(geometry.getX() + 3.0f,
                                            geometry.getRight() - textW - 3.0f,
                                            centreX - textW * 0.5f);
            g.setFont(font);
            g.setColour(colour);
            g.drawText(text, juce::roundToInt(left), juce::roundToInt(y),
                       juce::jmax(1, juce::roundToInt(textW)), juce::roundToInt(labelHeight),
                       juce::Justification::centred);
        };

        const bool meanLate = meanClamped > 0.0f;
        const float meanBarX = meanLate ? cursorX - meanWidth : cursorX;
        const float meanLabelX = meanLate ? cursorX - meanWidth * 0.5f
                                          : cursorX + meanWidth * 0.5f;

        drawLabel(juce::String::formatted("Consistency %d ms", juce::roundToInt(stats.consistencyMs)),
                  cursorX + consistencyWidth * 0.5f, consistencyLabelY, consistencyColour);
        drawLabel(juce::String::formatted("mean %+d ms", juce::roundToInt(stats.mean)),
                  meanLabelX, meanLabelY, meanColour);

        if (consistencyWidth > 0.5f) {
            g.setColour(consistencyColour);
            g.fillRoundedRectangle(cursorX, consistencyBarY, consistencyWidth, barHeight, 3.0f);
        }

        if (meanWidth > 0.5f) {
            g.setColour(meanColour);
            g.fillRoundedRectangle(meanBarX, meanBarY, meanWidth, barHeight, 3.0f);
        }
    }
}

void HitGraph::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff15171c));

    const auto geometry = getGeometry();
    const float graphX = geometry.getX();
    const float graphW = geometry.getWidth();
    const float graphTop = geometry.getY();
    const float graphH = geometry.getHeight();
    const auto xForTime = [&](double t) {
        return drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW);
    };
    const bool isStopped = stopped.load(std::memory_order_relaxed);

    // Snapshot visible hits under the lock; draw from the copy after unlocking.
    // Scratch vectors are members to avoid per-frame allocations while running.
    visibleScratch.clear();
    lanesScratch.clear();
    std::vector<drumkick::MidiHit> allStatsHits;
    const bool collectStats = isStopped && ! patternOverlayHits.empty();
    bool sessionHasHits = false;
    double lastHitTimeMs = -1.0;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        lanesScratch = drumkick::enabledKit(kit);
        sessionHasHits = ! hits.empty();

        if (collectStats)
            allStatsHits.reserve(hits.size());

        const double minTime = viewEndMs - visibleMs - drumkick::patternMatchWindowMs;
        const double maxTime = viewEndMs + drumkick::patternMatchWindowMs;

        for (const auto& hit : hits) {
            lastHitTimeMs = juce::jmax(lastHitTimeMs, hit.timeMs);

            if (collectStats)
                allStatsHits.push_back({ hit.note, hit.timeMs });

            if (hit.timeMs >= minTime && hit.timeMs <= maxTime)
                visibleScratch.push_back(hit);
        }
    }

    std::sort(visibleScratch.begin(), visibleScratch.end(),
              [](const Hit& a, const Hit& b) { return a.timeMs < b.timeMs; });

    const int laneCount = static_cast<int>(lanesScratch.size());
    const float rowH = getRowHeight(laneCount);
    const float axisY = getAxisY(graphTop, graphH, rowH, laneCount);
    const auto laneCenterY = [&](int row) {
        return graphTop + (static_cast<float>(row) + 0.5f) * rowH;
    };

    g.setColour(juce::Colour(0xff252932));
    g.drawRect(graphX, graphTop, graphW, graphH, 1.0f);

    const double beatMsSafe = juce::jmax(1.0, beatMs);

    drawTimelineGrid(g, geometry, axisY, viewEndMs, visibleMs,
                     { gridOriginMs, beatMs, gridBeatsPerBar, barsMode, gridQuantum });

    if (lanesScratch.empty()) {
        g.setColour(juce::Colour(0xff6b7382));
        g.setFont(15.0f);
        g.drawText("No drums in kit. Use Kit to add drums.",
                   static_cast<int>(graphX), static_cast<int>(graphTop),
                   static_cast<int>(graphW), static_cast<int>(graphH),
                   juce::Justification::centred);
    }

    // Map MIDI note -> visible lane; -1 means the note is disabled/not in the kit.
    std::array<int, 128> rowForNote;
    rowForNote.fill(-1);

    for (size_t row = 0; row < lanesScratch.size(); ++row)
        rowForNote[static_cast<size_t>(lanesScratch[row].note)] = static_cast<int>(row);

    const float labelFontSize = rowH >= 18.0f ? 14.0f : (rowH >= 12.0f ? 12.0f : 10.0f);

    for (size_t row = 0; row < lanesScratch.size(); ++row) {
        const float y = graphTop + static_cast<float>(row) * rowH;
        g.setColour(juce::Colour(0xff20242c));
        g.drawHorizontalLine(juce::roundToInt(y + rowH * 0.5f), graphX, graphX + graphW);
        g.setColour(juce::Colour(0xffc3c9d4));
        g.setFont(labelFontSize);
        g.drawText(drumkick::kitDrumName(lanesScratch[row]),
                   4, static_cast<int>(y), static_cast<int>(graphX) - 12,
                   juce::jmax(12, static_cast<int>(rowH)),
                   juce::Justification::centredLeft);
    }

    const float intervalFontSize = rowH >= 28.0f ? 10.0f : 9.0f;
    const juce::Font intervalFont { juce::FontOptions(intervalFontSize) };

    markers.draw(g, { geometry, axisY, rowH, viewEndMs, visibleMs, beatMsSafe, barsMode });

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(geometry.toNearestInt());

        const float radius = 3.2f;

        lastHitTimeScratch.assign(lanesScratch.size(), -1.0);
        lastHitXScratch.assign(lanesScratch.size(), 0.0f);

        if (! patternOverlayHits.empty() && beatMs > 0.0 && gridBeatsPerBar > 0) {
            // The pattern repeats every loopSteps; tile it across the visible
            // window as X marks. The 4000-repetition cap keeps zoomed-far-out
            // views (tiny loopMs) from turning into a huge nested loop.
            const double stepMs = beatMs / static_cast<double>(drumkick::patternStepsPerBeat);
            const double loopMs = drumkick::patternLoopDurationMs(patternOverlayHits, beatMs,
                                                                 gridBeatsPerBar);

            if (loopMs > 0.0) {
                const double leftTime = viewEndMs - visibleMs;
                const double rightTime = viewEndMs;
                const long long firstRep = juce::jmax(
                    0LL, static_cast<long long>(
                             std::floor((leftTime - gridOriginMs) / loopMs)));
                const long long lastRep = static_cast<long long>(
                    std::floor((rightTime - gridOriginMs) / loopMs));

                if (lastRep - firstRep <= 4000) {
                    constexpr float overlayHalf = 4.5f;

                    for (long long rep = firstRep; rep <= lastRep; ++rep) {
                        const double repOrigin = gridOriginMs + static_cast<double>(rep) * loopMs;

                        for (const auto& hit : patternOverlayHits) {
                            if (hit.note < 0 || hit.note >= 128 || hit.step < 0)
                                continue;

                            const int row = rowForNote[static_cast<size_t>(hit.note)];
                            if (row < 0)
                                continue;

                            const double timeMs = repOrigin + static_cast<double>(hit.step) * stepMs;
                            if (timeMs < leftTime || timeMs > rightTime)
                                continue;

                            const float x = xForTime(timeMs);
                            const float y = laneCenterY(row);
                            g.setColour(noteColour(hit.note).darker(0.5f));
                            g.drawLine(x - overlayHalf, y - overlayHalf,
                                       x + overlayHalf, y + overlayHalf, 1.8f);
                            g.drawLine(x - overlayHalf, y + overlayHalf,
                                       x + overlayHalf, y - overlayHalf, 1.8f);
                        }
                    }
                }
            }
        }

        if (isStopped) {
            // Draw interval labels first so the hit dots remain visible on top.
            for (const auto& hit : visibleScratch) {
                const int row = rowForNote[static_cast<size_t>(hit.note)];
                if (row < 0)
                    continue;

                const float x = xForTime(hit.timeMs);
                if (x < graphX - radius || x > graphX + graphW + radius)
                    continue;

                const float y = laneCenterY(row);

                double& lastTime = lastHitTimeScratch[static_cast<size_t>(row)];
                float& lastX = lastHitXScratch[static_cast<size_t>(row)];

                if (lastTime >= 0.0 && hit.timeMs > lastTime
                    && lastX >= graphX + radius && x <= graphX + graphW - radius)
                    drawIntervalLabel(g, intervalFont, lastX, x, hit.timeMs - lastTime, y,
                                      radius + 4.0f, juce::Colour(0xff9aa6ba),
                                      juce::Colour(0xfff2f5fa), beatMsSafe, barsMode, graphX, graphW);

                lastTime = hit.timeMs;
                lastX = x;
            }
        }

        for (const auto& hit : visibleScratch) {
            const int row = rowForNote[static_cast<size_t>(hit.note)];
            if (row < 0)
                continue;

            const float x = xForTime(hit.timeMs);
            if (x < graphX - radius || x > graphX + graphW + radius)
                continue;

            const float y = laneCenterY(row);

            if (! isStopped && hit.hasError) {
                const float height = drumkick::timingErrorBarHeight(hit.errorMs, rowH);
                const float direction = hit.errorMs < 0.0 ? 1.0f : -1.0f;
                g.setColour(timingSeverityColour(hit.errorMs));
                g.drawLine(x, y, x, y + direction * height, 3.0f);
                g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
            }
            else {
                g.setColour(noteColour(hit.note));
                g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
            }
        }

        if (isStopped && sessionHasHits
            && ! patternOverlayHits.empty() && beatMs > 0.0 && gridBeatsPerBar > 0) {
            constexpr double maxErrorMs = 100.0;
            const double stepMs = beatMs / static_cast<double>(drumkick::patternStepsPerBeat);
            const double loopMs = drumkick::patternLoopDurationMs(patternOverlayHits, beatMs,
                                                                   gridBeatsPerBar);

            if (loopMs > 0.0) {
                struct PatternEvent {
                    int row;
                    double timeMs;
                    bool matched;
                };

                const double leftTime = viewEndMs - visibleMs;
                const double rightTime = viewEndMs;
                const long long firstRep = juce::jmax(
                    0LL, static_cast<long long>(std::floor(
                             (leftTime - maxErrorMs - gridOriginMs) / loopMs)));
                const long long lastRep = static_cast<long long>(
                    std::floor((rightTime + maxErrorMs - gridOriginMs) / loopMs));

                if (lastRep >= firstRep && lastRep - firstRep <= 4000) {
                    std::vector<PatternEvent> events;

                    for (long long rep = firstRep; rep <= lastRep; ++rep) {
                        const double repOrigin = gridOriginMs + static_cast<double>(rep) * loopMs;

                        for (const auto& hit : patternOverlayHits) {
                            if (hit.note < 0 || hit.note >= 128 || hit.step < 0)
                                continue;

                            const int row = rowForNote[static_cast<size_t>(hit.note)];
                            if (row < 0)
                                continue;

                            const double timeMs = repOrigin + static_cast<double>(hit.step) * stepMs;
                            if (timeMs >= leftTime - maxErrorMs && timeMs <= rightTime + maxErrorMs)
                                events.push_back({ row, timeMs, false });
                        }
                    }

                    const auto colourFor = [](drumkick::TimingErrorClass cls) {
                        switch (cls) {
                            case drumkick::TimingErrorClass::Perfect:
                                return juce::Colour(0xff35d07f);
                            case drumkick::TimingErrorClass::Good:
                                return juce::Colour(0xffc6e84a);
                            case drumkick::TimingErrorClass::Ok:
                                return juce::Colour(0xffffc857);
                            case drumkick::TimingErrorClass::Bad:
                                return juce::Colour(0xffff4d4f);
                            case drumkick::TimingErrorClass::Missed:
                                return juce::Colour(0xffff0000);
                        }

                        return juce::Colour(0xffff0000);
                    };

                    for (const auto& hit : visibleScratch) {
                        const int row = rowForNote[static_cast<size_t>(hit.note)];
                        if (row < 0)
                            continue;

                        const float x = xForTime(hit.timeMs);
                        if (x < graphX || x > graphX + graphW)
                            continue;

                        const float y = laneCenterY(row);
                        double bestDiff = 0.0;
                        double bestAbsDiff = maxErrorMs + 1.0;
                        PatternEvent* bestEvent = nullptr;

                        for (auto& event : events) {
                            if (event.row != row || event.matched)
                                continue;

                            const double diff = hit.timeMs - event.timeMs;
                            const double absDiff = std::abs(diff);

                            if (absDiff < bestAbsDiff) {
                                bestAbsDiff = absDiff;
                                bestDiff = diff;
                                bestEvent = &event;
                            }
                        }

                        if (bestEvent != nullptr && bestAbsDiff <= maxErrorMs) {
                            bestEvent->matched = true;
                            const auto cls = drumkick::timingErrorClass(bestDiff);
                            const auto colour = colourFor(cls);
                            const float height = drumkick::timingErrorBarHeight(bestDiff, rowH);
                            const float direction = bestDiff < 0.0 ? 1.0f : -1.0f;
                            g.setColour(colour);
                            g.drawLine(x, y, x, y + direction * height, 3.0f);
                            g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
                        }
                        else {
                            g.setColour(juce::Colour(0xffff9f0a));
                            g.drawEllipse(x - 5.5f, y - 5.5f, 11.0f, 11.0f, 2.0f);
                        }
                    }

                    for (const auto& event : events) {
                        if (event.matched || event.timeMs < leftTime || event.timeMs > rightTime)
                            continue;

                        const float x = xForTime(event.timeMs);
                        const float y = laneCenterY(event.row);
                        g.setColour(colourFor(drumkick::TimingErrorClass::Missed));
                        g.drawEllipse(x - 6.5f, y - 6.5f, 13.0f, 13.0f, 2.0f);
                    }
                }
            }
        }
    }

    if (collectStats && sessionHasHits && beatMs > 0.0 && gridBeatsPerBar > 0)
        drawPatternBarStats(g, geometry, viewEndMs, visibleMs, gridOriginMs, beatMs,
                            gridBeatsPerBar, patternOverlayHits, rowForNote, allStatsHits,
                            lastHitTimeMs);

    const double cursorTimeMs = isStopped ? gridOriginMs : liveEndMs;
    const float cursorX = static_cast<float>(juce::roundToInt(xForTime(cursorTimeMs)));

    if (! isStopped)
        drawLiveTimingBars(g, geometry, cursorX, liveTimingStats);

    if (cursorX >= graphX && cursorX <= graphX + graphW) {
        g.setColour(juce::Colours::white);
        g.fillRect(cursorX, graphTop, 1.0f, axisY - graphTop);
    }
}

void HitGraph::handleGraphTap(const juce::Point<float>& pos) {
    const int labelIndex = markers.hitTestLabel(pos);

    if (labelIndex >= 0) {
        openMarkerDialog(labelIndex);
        return;
    }

    const auto geometry = getGeometry();
    const float graphW = geometry.getWidth();
    const auto xForTime = [&](double t) {
        return drumkick::timeToX(t, viewEndMs, visibleMs, geometry.getX(), graphW);
    };

    if (pos.x < geometry.getX() || pos.x > geometry.getX() + graphW)
        return;

    std::vector<drumkick::KitDrum> laneOrder;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        laneOrder = drumkick::enabledKit(kit);
    }

    const int laneCount = static_cast<int>(laneOrder.size());
    const float rowH = getRowHeight(laneCount);
    const float axisY = getAxisY(geometry.getY(), geometry.getHeight(), rowH, laneCount);

    if (pos.y < geometry.getY() || pos.y > axisY)
        return;

    // Tap priority: marker label, marker line, nearest hit, then snapped free time.
    const int lineIndex = markers.hitTestLine(pos.x, viewEndMs, visibleMs, geometry);

    if (lineIndex >= 0) {
        markers.toggleSelection(static_cast<size_t>(lineIndex));
        repaint();
        return;
    }

    std::array<int, 128> rowForNote;
    rowForNote.fill(-1);

    for (size_t row = 0; row < laneOrder.size(); ++row)
        rowForNote[static_cast<size_t>(laneOrder[row].note)] = static_cast<int>(row);

    double bestTime = 0.0;
    float bestDistance = 18.0f;
    bool foundNote = false;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        const double minTime = viewEndMs - visibleMs - 50.0;
        const double maxTime = viewEndMs;

        for (const auto& hit : hits) {
            if (hit.timeMs < minTime || hit.timeMs > maxTime)
                continue;

            const int row = rowForNote[static_cast<size_t>(hit.note)];
            if (row < 0)
                continue;

            const float x = xForTime(hit.timeMs);
            if (x < geometry.getX() || x > geometry.getX() + graphW)
                continue;

            const float y = geometry.getY() + (static_cast<float>(row) + 0.5f) * rowH;
            const float distance = pos.getDistanceFrom(juce::Point<float>(x, y));

            if (distance <= bestDistance) {
                bestDistance = distance;
                bestTime = hit.timeMs;
                foundNote = true;
            }
        }
    }

    // Priority: label tap -> marker line tap -> nearest hit within 18px -> free
    // time snapped to the active grid (only if within ~8px of the snap point).
    const double clickTimeMs = xToTimeMs(pos.x);
    const double snapOffsetMs = 8.0 / graphW * visibleMs;
    const double snappedTimeMs = drumkick::snapToPatternGridMs(clickTimeMs, gridOriginMs, beatMs,
                                                              gridQuantum, snapOffsetMs);
    if (stopped.load(std::memory_order_relaxed)) {
        markers.add(foundNote ? bestTime : snappedTimeMs);
        repaint();
    }
}
