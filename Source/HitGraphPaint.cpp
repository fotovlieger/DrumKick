// HitGraph painting and tap-to-marker interaction.
#include "HitGraph.h"

#include "UiComponents.h"

#include <algorithm>
#include <array>
#include <cmath>

void HitGraph::paint(juce::Graphics& g) {
        g.fillAll(juce::Colour(0xff15171c));

        const auto geometry = getGeometry();
        const float graphX = geometry.getX();
        const float graphW = geometry.getWidth();
        const float graphTop = geometry.getY();
        const float graphH = geometry.getHeight();

        visibleScratch.clear();
        lanesScratch.clear();
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            lanesScratch = drumkick::enabledKit(kit);

            const double minTime = viewEndMs - visibleMs - 50.0;
            const double maxTime = viewEndMs;

            for (const auto& hit : hits)
                if (hit.timeMs >= minTime && hit.timeMs <= maxTime)
                    visibleScratch.push_back(hit);
        }

        std::sort(visibleScratch.begin(), visibleScratch.end(),
                  [](const Hit& a, const Hit& b) { return a.timeMs < b.timeMs; });

        const int laneCount = static_cast<int>(lanesScratch.size());
        const float rowH = getRowHeight(laneCount);
        const float axisY = getAxisY(graphTop, graphH, rowH, laneCount);

        g.setColour(juce::Colour(0xff252932));
        g.drawRect(graphX, graphTop, graphW, graphH, 1.0f);

        const double beatMsSafe = juce::jmax(1.0, beatMs);

        const auto intervalText = [&](double deltaMs) {
            return barsMode ? juce::String(drumkick::formatNoteInterval(deltaMs, beatMsSafe))
                            : juce::String(drumkick::formatSecondsInterval(deltaMs));
        };

        const auto drawArrow = [&](float fromX, float toX, bool pointsLeft, float y) {
            g.drawLine(fromX, y, toX, y, 1.2f);
            const float dir = pointsLeft ? 1.0f : -1.0f;
            g.drawLine(toX, y, toX + dir * 3.5f, y - 2.5f, 1.2f);
            g.drawLine(toX, y, toX + dir * 3.5f, y + 2.5f, 1.2f);
        };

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

        std::array<int, 128> rowForNote;
        rowForNote.fill(-1);

        for (size_t row = 0; row < lanesScratch.size(); ++row)
            rowForNote[static_cast<size_t>(lanesScratch[row].note)] = static_cast<int>(row);

        const float labelFontSize = rowH >= 18.0f ? 12.0f : (rowH >= 12.0f ? 10.0f : 8.0f);

        if (laneDragIndex >= 0 && static_cast<size_t>(laneDragIndex) < lanesScratch.size()) {
            g.setColour(juce::Colour(0x224a90ff));
            g.fillRect(0.0f,
                       graphTop + static_cast<float>(laneDragIndex) * rowH,
                       static_cast<float>(getWidth()),
                       rowH);
        }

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

        const auto drawIntervalLabel = [&](float x1, float x2, double deltaMs, float y, float clearance,
                                           juce::Colour arrowColour, juce::Colour textColour) {
            if (deltaMs <= 0.0)
                return;

            if (x1 < graphX + 2.0f || x2 > graphX + graphW - 2.0f)
                return;

            const juce::String text = intervalText(deltaMs);
            const float textW = juce::GlyphArrangement::getStringWidth(intervalFont, text);
            const float gap = x2 - x1;
            const float minArrow = 7.0f;
            const float labelPad = 5.0f;
            const float need = textW + 2.0f * labelPad + 2.0f * minArrow + 2.0f * clearance;

            if (gap < need)
                return;

            const float midX = (x1 + x2) * 0.5f;
            const float labelLeft = midX - textW * 0.5f;
            const float labelRight = midX + textW * 0.5f;
            const float leftArrowEnd = x1 + clearance;
            const float rightArrowEnd = x2 - clearance;
            const float leftArrowStart = labelLeft - labelPad;
            const float rightArrowStart = labelRight + labelPad;

            if (leftArrowStart - leftArrowEnd < minArrow || rightArrowEnd - rightArrowStart < minArrow)
                return;

            g.setColour(arrowColour);
            drawArrow(leftArrowStart, leftArrowEnd, true, y);
            drawArrow(rightArrowStart, rightArrowEnd, false, y);

            g.setColour(juce::Colour(0xff15171c));
            g.fillRect(juce::Rectangle<float>(labelLeft - 2.0f, y - 7.0f, textW + 4.0f, 14.0f));
            g.setColour(textColour);
            g.setFont(intervalFont);
            g.drawText(text, juce::roundToInt(labelLeft), juce::roundToInt(y - 7.0f),
                       juce::jmax(1, juce::roundToInt(textW) + 1), 14, juce::Justification::centred);
        };

        markerLabelBounds.assign(markers.size(), {});

        for (size_t i = 0; i < markers.size(); ++i) {
            const float x = drumkick::timeToX(markers[i].timeMs, viewEndMs, visibleMs, graphX, graphW);

            if (x < graphX || x > graphX + graphW)
                continue;

            const bool selected = isMarkerSelected(i);
            const float lineWidth = selected ? 2.0f : 1.0f;
            g.setColour(selected ? juce::Colour(0xffffd166) : juce::Colour(0xffd9a441));
            g.fillRect(x - lineWidth * 0.5f, graphTop, lineWidth, axisY - graphTop);

            const auto& label = markers[i].label.isNotEmpty() ? markers[i].label : juce::String("M");
            const float textW = juce::GlyphArrangement::getStringWidth(intervalFont, label);
            const float boxW = textW + 10.0f;
            const float boxH = 15.0f;
            const float boxX = juce::jlimit(graphX, juce::jmax(graphX, graphX + graphW - boxW), x - boxW * 0.5f);
            const juce::Rectangle<float> box(boxX, axisY + 19.0f, boxW, boxH);
            markerLabelBounds[i] = box.expanded(7.0f, 6.0f);

            g.setColour(selected ? juce::Colour(0xff3a2c12) : juce::Colour(0xff20242c));
            g.fillRoundedRectangle(box, 3.0f);
            g.setColour(selected ? juce::Colour(0xffffb84d) : juce::Colour(0xff5f6b82));
            g.drawRoundedRectangle(box, 3.0f, 1.0f);
            g.setColour(selected ? juce::Colour(0xffffffff) : juce::Colour(0xffe6eaf0));
            g.setFont(intervalFont);
            g.drawText(label, box.toNearestInt(), juce::Justification::centred);
        }

        for (size_t i = 0; i + 1 < markers.size(); ++i) {
            const float x1 = drumkick::timeToX(markers[i].timeMs, viewEndMs, visibleMs, graphX, graphW);
            const float x2 = drumkick::timeToX(markers[i + 1].timeMs, viewEndMs, visibleMs, graphX, graphW);
            drawIntervalLabel(x1, x2, markers[i + 1].timeMs - markers[i].timeMs, axisY - 8.0f, 4.0f,
                              juce::Colour(0xff9aa6ba), juce::Colour(0xfff2f5fa));
        }

        if (selectedMarkerIds.size() == 2) {
            int first = -1;
            int second = -1;

            for (size_t i = 0; i < markers.size(); ++i) {
                if (! isMarkerSelected(i))
                    continue;

                if (first < 0) {
                    first = static_cast<int>(i);
                }
                else {
                    second = static_cast<int>(i);
                    break;
                }
            }

            if (first >= 0 && second >= 0) {
                const auto& a = markers[static_cast<size_t>(first)];
                const auto& b = markers[static_cast<size_t>(second)];
                const float x1 = drumkick::timeToX(a.timeMs, viewEndMs, visibleMs, graphX, graphW);
                const float x2 = drumkick::timeToX(b.timeMs, viewEndMs, visibleMs, graphX, graphW);
                drawIntervalLabel(x1, x2, b.timeMs - a.timeMs, axisY - 8.0f - rowH / 3.0f, 4.0f,
                                  juce::Colour(0xffffd166), juce::Colour(0xffffd166));
            }
        }

        {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(geometry.toNearestInt());

            const float radius = 3.2f;

            lastHitTimeScratch.assign(lanesScratch.size(), -1.0);
            lastHitXScratch.assign(lanesScratch.size(), 0.0f);

            if (! patternOverlayHits.empty() && beatMs > 0.0 && gridBeatsPerBar > 0) {
                const int stepsPerBar = gridBeatsPerBar * 4;
                long long maxStep = 0;

                for (const auto& hit : patternOverlayHits)
                    maxStep = juce::jmax(maxStep, static_cast<long long>(hit.step));

                const long long loopSteps = ((maxStep / stepsPerBar) + 1) * stepsPerBar;
                const double stepMs = beatMs * 0.25;
                const double loopMs = static_cast<double>(loopSteps) * stepMs;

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

                                const float x = drumkick::timeToX(timeMs, viewEndMs, visibleMs,
                                                                  graphX, graphW);
                                const float y = graphTop + static_cast<float>(row) * rowH + rowH * 0.5f;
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

            for (const auto& hit : visibleScratch) {
                const int row = rowForNote[static_cast<size_t>(hit.note)];
                if (row < 0)
                    continue;

                const float x = drumkick::timeToX(hit.timeMs, viewEndMs, visibleMs, graphX, graphW);
                if (x < graphX - radius || x > graphX + graphW + radius)
                    continue;

                const float y = graphTop + static_cast<float>(row) * rowH + rowH * 0.5f;

                double& lastTime = lastHitTimeScratch[static_cast<size_t>(row)];
                float& lastX = lastHitXScratch[static_cast<size_t>(row)];

                if (lastTime >= 0.0 && hit.timeMs > lastTime
                    && lastX >= graphX + radius && x <= graphX + graphW - radius)
                    drawIntervalLabel(lastX, x, hit.timeMs - lastTime, y, radius + 4.0f,
                                      juce::Colour(0xff9aa6ba), juce::Colour(0xfff2f5fa));

                lastTime = hit.timeMs;
                lastX = x;
            }

            for (const auto& hit : visibleScratch) {
                const int row = rowForNote[static_cast<size_t>(hit.note)];
                if (row < 0)
                    continue;

                const float x = drumkick::timeToX(hit.timeMs, viewEndMs, visibleMs, graphX, graphW);
                if (x < graphX - radius || x > graphX + graphW + radius)
                    continue;

                const float y = graphTop + static_cast<float>(row) * rowH + rowH * 0.5f;
                g.setColour(noteColour(hit.note));
                g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
            }
        }
    }

void HitGraph::handleGraphTap(const juce::Point<float>& pos) {
        for (size_t i = 0; i < markerLabelBounds.size() && i < markers.size(); ++i) {
            if (markerLabelBounds[i].contains(pos)) {
                openMarkerDialog(static_cast<int>(i));
                return;
            }
        }

        const auto geometry = getGeometry();

        if (pos.x < geometry.getX() || pos.x > geometry.getX() + geometry.getWidth())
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

        for (size_t i = 0; i < markers.size(); ++i) {
            const float markerX = drumkick::timeToX(markers[i].timeMs, viewEndMs, visibleMs,
                                                    geometry.getX(), geometry.getWidth());

            if (std::abs(pos.x - markerX) <= 10.0f) {
                toggleMarkerSelection(i);
                return;
            }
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

                const float x = drumkick::timeToX(hit.timeMs, viewEndMs, visibleMs,
                                                  geometry.getX(), geometry.getWidth());
                if (x < geometry.getX() || x > geometry.getX() + geometry.getWidth())
                    continue;

                const float y = geometry.getY() + static_cast<float>(row) * rowH + rowH * 0.5f;
                const float distance = pos.getDistanceFrom(juce::Point<float>(x, y));

                if (distance <= bestDistance) {
                    bestDistance = distance;
                    bestTime = hit.timeMs;
                    foundNote = true;
                }
            }
        }

        const double clickTimeMs = xToTimeMs(pos.x);
        const double snapOffsetMs = 8.0 / geometry.getWidth() * visibleMs;
        const double snappedTimeMs = drumkick::snapToSixteenthMs(clickTimeMs, gridOriginMs, beatMs,
                                                                 snapOffsetMs);
        addMarker(foundNote ? bestTime : snappedTimeMs);
    }
