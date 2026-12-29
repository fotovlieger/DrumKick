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
                             const std::vector<drumkick::MidiHit>& hits, double lastHitTimeMs) {
        if (patternHits.empty() || hits.empty() || beatMs <= 0.0 || beatsPerBar <= 0)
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

        const int stepsPerBar = juce::jmax(1, beatsPerBar) * 4;
        const int loopSteps = drumkick::patternLoopSteps(maxStep, stepsPerBar);
        const double stepMs = beatMs * 0.25;
        std::vector<drumkick::PatternEvent> events;

        for (long long bar = juce::jmax(0LL, firstVisibleBar - 1);
             bar <= lastVisibleBar + 1; ++bar) {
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
        }

        if (events.empty())
            return;

        const auto stats = drumkick::computeBarPatternStats(
            hits, events, originMs, beatMs, beatsPerBar, lastHitTimeMs,
            firstVisibleBar, lastVisibleBar);

        const juce::Font font { juce::FontOptions(12.0f) };
        constexpr float lineHeight = 15.0f;
        constexpr float padding = 7.0f;
        constexpr float margin = 6.0f;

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
            const juce::String firstLine = barStats.matched > 0
                ? juce::String::formatted("min %+d  max %+d ms",
                                          juce::roundToInt(barStats.minErrorMs),
                                          juce::roundToInt(barStats.maxErrorMs))
                : juce::String("min --  max -- ms");
            const juce::String secondLine = barStats.matched > 0
                ? juce::String::formatted("avg %+d  std %d ms",
                                          juce::roundToInt(barStats.meanErrorMs),
                                          juce::roundToInt(barStats.stdErrorMs))
                : juce::String("avg --  std -- ms");
            const juce::String thirdLine = juce::String::formatted(
                "missed %d  extra %d", barStats.missed, barStats.extra);
            const float textWidth = juce::jmax(
                juce::GlyphArrangement::getStringWidth(font, firstLine),
                juce::jmax(juce::GlyphArrangement::getStringWidth(font, secondLine),
                           juce::GlyphArrangement::getStringWidth(font, thirdLine)));
            const float boxWidth = textWidth + 2.0f * padding;
            const float boxHeight = 3.0f * lineHeight + 2.0f * padding;
            const float boxX = barX2 - boxWidth - margin;
            const float boxY = geometry.getY() + margin;

            if (boxX < barX1 + margin || boxY + boxHeight > geometry.getBottom())
                continue;

            const juce::Rectangle<float> box(boxX, boxY, boxWidth, boxHeight);
            g.setColour(juce::Colour(0xb015171c));
            g.fillRoundedRectangle(box, 5.0f);
            g.setColour(juce::Colour(0xa05f6b82));
            g.drawRoundedRectangle(box, 5.0f, 1.0f);

            g.setFont(font);
            g.setColour(juce::Colour(0xffe6eaf0));
            const int textX = juce::roundToInt(boxX + padding);
            const int textY = juce::roundToInt(boxY + padding);
            const int textW = juce::jmax(1, juce::roundToInt(textWidth) + 1);
            const int lineH = juce::roundToInt(lineHeight);
            g.drawText(firstLine, textX, textY, textW, lineH,
                       juce::Justification::centredLeft);
            g.drawText(secondLine, textX, textY + lineH, textW, lineH,
                       juce::Justification::centredLeft);
            g.drawText(thirdLine, textX, textY + 2 * lineH, textW, lineH,
                       juce::Justification::centredLeft);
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

    // Snapshot visible hits under the lock; draw from the copy after unlocking.
    // Scratch vectors are members to avoid per-frame allocations while running.
    visibleScratch.clear();
    lanesScratch.clear();
    bool sessionHasHits = false;
    double lastHitTimeMs = -1.0;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        lanesScratch = drumkick::enabledKit(kit);
        sessionHasHits = ! hits.empty();

        const double minTime = viewEndMs - visibleMs - drumkick::patternMatchWindowMs;
        const double maxTime = viewEndMs + drumkick::patternMatchWindowMs;

        for (const auto& hit : hits) {
            lastHitTimeMs = juce::jmax(lastHitTimeMs, hit.timeMs);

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
                     { gridOriginMs, beatMs, gridBeatsPerBar, barsMode });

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
            const double stepMs = beatMs * 0.25;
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

        for (const auto& hit : visibleScratch) {
            const int row = rowForNote[static_cast<size_t>(hit.note)];
            if (row < 0)
                continue;

            const float x = xForTime(hit.timeMs);
            if (x < graphX - radius || x > graphX + graphW + radius)
                continue;

            const float y = laneCenterY(row);
            g.setColour(noteColour(hit.note));
            g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
        }

        if (stopped.load(std::memory_order_relaxed) && sessionHasHits
            && ! patternOverlayHits.empty() && beatMs > 0.0 && gridBeatsPerBar > 0) {
            constexpr double maxErrorMs = 100.0;
            const double stepMs = beatMs * 0.25;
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

    if (stopped.load(std::memory_order_relaxed) && sessionHasHits
        && ! patternOverlayHits.empty() && beatMs > 0.0 && gridBeatsPerBar > 0) {
        std::vector<drumkick::MidiHit> statsHits;
        statsHits.reserve(visibleScratch.size());

        for (const auto& hit : visibleScratch)
            if (hit.note >= 0 && hit.note < 128
                && rowForNote[static_cast<size_t>(hit.note)] >= 0)
                statsHits.push_back({ hit.note, hit.timeMs });

        drawPatternBarStats(g, geometry, viewEndMs, visibleMs, gridOriginMs, beatMs,
                            gridBeatsPerBar, patternOverlayHits, rowForNote, statsHits,
                            lastHitTimeMs);
    }

    const double cursorTimeMs = stopped.load(std::memory_order_relaxed) ? gridOriginMs : liveEndMs;
    const float cursorX = static_cast<float>(juce::roundToInt(xForTime(cursorTimeMs)));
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
    // time snapped to the nearest 1/16 (only if within ~8px of the snap point).
    const double clickTimeMs = xToTimeMs(pos.x);
    const double snapOffsetMs = 8.0 / graphW * visibleMs;
    const double snappedTimeMs = drumkick::snapToSixteenthMs(clickTimeMs, gridOriginMs, beatMs,
                                                             snapOffsetMs);
    if (stopped.load(std::memory_order_relaxed)) {
        markers.add(foundNote ? bestTime : snappedTimeMs);
        repaint();
    }
}
