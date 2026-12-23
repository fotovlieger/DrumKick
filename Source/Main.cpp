#include <juce_audio_utils/juce_audio_utils.h>

#include "DrumLogic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

#if JUCE_ANDROID
 #include <jni.h>
 #include <juce_core/native/juce_JNIHelpers_android.h>
#endif

#ifndef JUCE_APPLICATION_VERSION_STRING
 #define JUCE_APPLICATION_VERSION_STRING "0.1.13"
#endif

namespace {
    juce::Colour noteColour(int note) {
        if (note == 35 || note == 36) return juce::Colour(0xffff4d4d);        // kick
        if (note == 38 || note == 39 || note == 40) return juce::Colour(0xffff9e2e); // snare
        if (note == 42 || note == 44 || note == 46) return juce::Colour(0xffffe04d); // hi-hat
        if (note >= 41 && note <= 50) return juce::Colour(0xff4db8ff);        // toms
        if (note >= 51 && note <= 59) return juce::Colour(0xffb07dff);        // cymbals / perc
        return juce::Colour(0xffa0a6b0);
    }

    class MetronomeButton : public juce::Button {
    public:
        MetronomeButton() : juce::Button("Metronome") {}

        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override {
            const auto bounds = getLocalBounds().toFloat().reduced(0.0f, 2.0f);
            const bool active = getToggleState();
            auto background = active ? juce::Colour(0xff2e4a6b) : juce::Colour(0xff242832);

            if (shouldDrawButtonAsDown)
                background = background.brighter(0.15f);
            else if (shouldDrawButtonAsHighlighted)
                background = background.brighter(0.08f);

            g.setColour(background);
            g.fillRoundedRectangle(bounds, 4.0f);
            g.setColour(active ? juce::Colour(0xff6fb6ff) : juce::Colour(0xff8b93a3));
            g.drawRoundedRectangle(bounds, 4.0f, 1.2f);

            const float cx = bounds.getCentreX();
            const float cy = bounds.getCentreY();
            const float bodyW = juce::jmin(bounds.getWidth() * 0.42f, bounds.getHeight() * 0.5f);
            const float bodyH = bounds.getHeight() * 0.62f;
            const auto iconColour = active ? juce::Colour(0xffffffff) : juce::Colour(0xffc3c9d4);
            g.setColour(iconColour);

            juce::Path body;
            body.startNewSubPath(cx - bodyW * 0.62f, cy + bodyH * 0.5f);
            body.lineTo(cx - bodyW * 0.26f, cy - bodyH * 0.5f);
            body.lineTo(cx + bodyW * 0.26f, cy - bodyH * 0.5f);
            body.lineTo(cx + bodyW * 0.62f, cy + bodyH * 0.5f);
            body.closeSubPath();
            g.strokePath(body, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

            const float topX = cx;
            const float topY = cy - bodyH * 0.42f;
            const float swing = bodyW * 0.35f;
            const float bottomY = cy + bodyH * 0.22f;
            g.drawLine(topX, topY, topX + swing, bottomY, 1.6f);

            const float weightT = 0.62f;
            const float wx = topX + swing * weightT;
            const float wy = topY + (bottomY - topY) * weightT;
            g.fillEllipse(wx - 2.8f, wy - 2.8f, 5.6f, 5.6f);

            g.drawLine(cx - bodyW * 0.75f, cy + bodyH * 0.5f,
                       cx + bodyW * 0.75f, cy + bodyH * 0.5f, 1.6f);
        }
    };

    juce::PropertiesFile::Options makeSettingsOptions() {
        juce::PropertiesFile::Options options;
        options.applicationName = "DrumKick";
        options.filenameSuffix = ".settings";
        options.folderName = "DrumKick";
        options.osxLibrarySubFolder = "Application Support";
        options.millisecondsBeforeSaving = 300;
        return options;
    }
}

class HitGraph : public juce::Component
#if ! JUCE_ANDROID
                 , private juce::Timer
#endif
{
public:
    struct Hit {
        int note;
        double timeMs;
    };

    HitGraph() {
        liveEndMs = viewEndMs = juce::Time::getMillisecondCounterHiRes();
        visibleScratch.reserve(512);
        lanesScratch.reserve(32);

       #if JUCE_ANDROID
        vblank = std::make_unique<juce::VBlankAttachment>(this, [this](double timeSec) {
            tick(timeSec * 1000.0);
        });
       #else
        startTimerHz(60);
       #endif
    }

    void addHit(int note, double timeMs) {
        if (note < 0 || note >= 128)
            return;

        const juce::SpinLock::ScopedLockType lock(hitLock);

        if (hits.size() >= 20000)
            hits.erase(hits.begin(), hits.begin() + 4000);

        hits.push_back({ note, timeMs });

        if (! laneSeen[static_cast<size_t>(note)]) {
            laneSeen[static_cast<size_t>(note)] = true;
            lanes.push_back(note);
        }
    }

    void setPaused(bool shouldPause) {
        bool changed = false;

        if (shouldPause) {
            if (! paused.load(std::memory_order_relaxed)) {
                viewEndMs = juce::Time::getMillisecondCounterHiRes();
                pausedEndMs = viewEndMs;
                paused.store(true, std::memory_order_relaxed);
                changed = true;
            }
        }
        else {
            if (paused.exchange(false, std::memory_order_relaxed)) {
                liveEndMs = viewEndMs = juce::Time::getMillisecondCounterHiRes();
                changed = true;
            }
        }

        if (changed) {
            if (onPauseChanged)
                onPauseChanged(shouldPause);

            repaint();
        }
    }

    bool isPaused() const {
        return paused.load(std::memory_order_relaxed);
    }

    std::function<void(bool)> onPauseChanged;

    double getVisibleMs() const { return visibleMs; }

    std::vector<int> getLanes() const {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        return lanes;
    }

    void setLanes(const std::vector<int>& newLanes) {
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            lanes.clear();
            laneSeen.fill(false);

            for (const int note : newLanes) {
                if (note >= 0 && note < 128 && ! laneSeen[static_cast<size_t>(note)]) {
                    laneSeen[static_cast<size_t>(note)] = true;
                    lanes.push_back(note);
                }
            }
        }

        repaint();
    }

    std::function<void()> onLanesReordered;

    void setVisibleMs(double ms) {
        visibleMs = drumkick::clampVisibleMs(ms);
        repaint();
    }

    void setGrid(double originMs, double newBeatMs, int newBeatsPerBar, bool shouldShowBars) {
        newBeatMs = juce::jmax(1.0, newBeatMs);
        newBeatsPerBar = juce::jmax(1, newBeatsPerBar);

        if (gridOriginMs == originMs && beatMs == newBeatMs
            && gridBeatsPerBar == newBeatsPerBar && barsMode == shouldShowBars)
            return;

        gridOriginMs = originMs;
        beatMs = newBeatMs;
        gridBeatsPerBar = newBeatsPerBar;
        barsMode = shouldShowBars;

        if (paused.load(std::memory_order_relaxed))
            repaint();
    }

    void paint(juce::Graphics& g) override {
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
            lanesScratch = lanes;

            const double minTime = viewEndMs - visibleMs - 50.0;
            const double maxTime = viewEndMs;

            for (const auto& hit : hits)
                if (hit.timeMs >= minTime && hit.timeMs <= maxTime)
                    visibleScratch.push_back(hit);
        }

        std::sort(visibleScratch.begin(), visibleScratch.end(),
                  [](const Hit& a, const Hit& b) { return a.timeMs < b.timeMs; });

        const float maxLaneHeight = getMaxLaneHeightPx();
        const float rowH = lanesScratch.empty()
                               ? 0.0f
                               : juce::jmin(graphH / static_cast<float>(lanesScratch.size()), maxLaneHeight);
        const float lanesBottom = graphTop + rowH * static_cast<float>(lanesScratch.size());
        const float axisY = lanesScratch.empty()
                                ? graphTop + graphH
                                : juce::jmin(lanesBottom + 12.0f, graphTop + graphH);

        g.setColour(juce::Colour(0xff252932));
        g.drawRect(graphX, graphTop, graphW, graphH, 1.0f);

        const double leftTime = viewEndMs - visibleMs;
        const double rightTime = viewEndMs;
        const double beatMsSafe = juce::jmax(1.0, beatMs);
        const int lineTop = juce::roundToInt(graphTop);
        const int lineBottom = juce::roundToInt(axisY);

        const auto colourBarLine = juce::Colour(0xff5f6b82);
        const auto colourQuarterLine = juce::Colour(0xff3c4454);
        const auto colourEighthLine = juce::Colour(0xff2a303b);

        const auto drawDottedLine = [&](float x, juce::Colour colour) {
            const int xi = juce::roundToInt(x);
            if (xi < static_cast<int>(graphX) || xi > static_cast<int>(graphX + graphW))
                return;

            g.setColour(colour);
            for (int y = lineTop; y < lineBottom; y += 8)
                g.fillRect(juce::Rectangle<float>(static_cast<float>(xi),
                                                  static_cast<float>(y),
                                                  1.0f,
                                                  static_cast<float>(juce::jmin(y + 3, lineBottom) - y)));
        };

        const auto drawSolidLine = [&](float x, juce::Colour colour) {
            g.setColour(colour);
            g.drawVerticalLine(juce::roundToInt(x), graphTop, axisY);
        };

        g.setFont(11.0f);

        const auto drawLabel = [&](float x, const juce::String& text, juce::Colour colour) {
            g.setColour(colour);
            const int labelX = juce::jlimit(static_cast<int>(graphX),
                                            static_cast<int>(graphX + graphW - 56.0f),
                                            juce::roundToInt(x) - 28);
            g.drawText(text, labelX, static_cast<int>(axisY + 3.0f), 56, 14,
                       juce::Justification::centred);
        };

        // 1/8 notes: dotted lines, skipped when too dense to be useful.
        const double eighthMs = beatMsSafe * 0.5;
        const double eighthPixelSpacing = eighthMs / visibleMs * graphW;
        if (eighthPixelSpacing >= 8.0) {
            const long long firstEighth = static_cast<long long>(
                std::floor((leftTime - gridOriginMs) / eighthMs));
            const long long lastEighth = static_cast<long long>(
                std::floor((rightTime - gridOriginMs) / eighthMs));

            if (lastEighth - firstEighth <= 4000) {
                for (long long k = firstEighth; k <= lastEighth; ++k) {
                    if ((k & 1LL) == 0)
                        continue; // on a quarter-note beat

                    const double t = gridOriginMs + static_cast<double>(k) * eighthMs;
                    drawDottedLine(drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW),
                                   colourEighthLine);
                }
            }
        }

        // 1/4 notes: solid lines (in Bars mode the measure beats are drawn brighter below).
        const double beatPixelSpacing = beatMsSafe / visibleMs * graphW;
        if (beatPixelSpacing >= 4.0) {
            const long long firstBeat = static_cast<long long>(
                std::floor((leftTime - gridOriginMs) / beatMsSafe));
            const long long lastBeat = static_cast<long long>(
                std::floor((rightTime - gridOriginMs) / beatMsSafe));

            if (lastBeat - firstBeat <= 4000) {
                for (long long k = firstBeat; k <= lastBeat; ++k) {
                    const long long inBar = ((k % gridBeatsPerBar) + gridBeatsPerBar) % gridBeatsPerBar;
                    if (barsMode && inBar == 0)
                        continue;

                    const double t = gridOriginMs + static_cast<double>(k) * beatMsSafe;
                    drawSolidLine(drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW),
                                  colourQuarterLine);
                }
            }
        }

        if (barsMode) {
            const double barMs = beatMsSafe * gridBeatsPerBar;
            const double barPixels = barMs / visibleMs * graphW;
            const int labelStep = barPixels >= 44.0
                                      ? 1
                                      : static_cast<int>(std::ceil(44.0 / juce::jmax(1.0, barPixels)));

            const long long firstBar = static_cast<long long>(
                std::floor((leftTime - gridOriginMs) / barMs));
            const long long lastBar = static_cast<long long>(
                std::floor((rightTime - gridOriginMs) / barMs));

            if (lastBar - firstBar <= 2000) {
                for (long long b = firstBar; b <= lastBar; ++b) {
                    const double t = gridOriginMs + static_cast<double>(b) * barMs;
                    const float x = drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW);
                    drawSolidLine(x, colourBarLine);

                    if (((b % labelStep) + labelStep) % labelStep == 0)
                        drawLabel(x, juce::String(b + 1), juce::Colour(0xffe6eaf0));
                }
            }
        }
        else {
            const double tickMs = drumkick::niceTickMs(visibleMs);
            const double tickPixels = tickMs / visibleMs * graphW;
            const int labelStep = tickPixels >= 44.0
                                      ? 1
                                      : static_cast<int>(std::ceil(44.0 / juce::jmax(1.0, tickPixels)));
            const int decimals = tickMs >= 1000.0
                                     ? 0
                                     : (tickMs >= 100.0 && std::fmod(tickMs, 100.0) == 0.0 ? 1 : 2);

            const long long firstTick = static_cast<long long>(
                std::floor((leftTime - gridOriginMs) / tickMs));
            const long long lastTick = static_cast<long long>(
                std::floor((rightTime - gridOriginMs) / tickMs));

            if (lastTick - firstTick <= 2000) {
                for (long long k = firstTick; k <= lastTick; ++k) {
                    const double t = gridOriginMs + static_cast<double>(k) * tickMs;
                    const float x = drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW);
                    drawSolidLine(x, colourBarLine);

                    if (((k % labelStep) + labelStep) % labelStep == 0) {
                        const double seconds = static_cast<double>(k) * tickMs / 1000.0;
                        drawLabel(x, juce::String(seconds, decimals) + "s", juce::Colour(0xffe6eaf0));
                    }
                }
            }
        }

        if (lanesScratch.empty()) {
            g.setColour(juce::Colour(0xff6b7382));
            g.setFont(15.0f);
            g.drawText("Waiting for MIDI drum hits...",
                       static_cast<int>(graphX), static_cast<int>(graphTop),
                       static_cast<int>(graphW), static_cast<int>(graphH),
                       juce::Justification::centred);
            return;
        }

        std::array<int, 128> rowForNote;
        rowForNote.fill(-1);

        for (size_t row = 0; row < lanesScratch.size(); ++row)
            rowForNote[static_cast<size_t>(lanesScratch[row])] = static_cast<int>(row);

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
            g.drawText(drumkick::drumName(lanesScratch[row]),
                       4, static_cast<int>(y), static_cast<int>(graphX) - 12,
                       juce::jmax(12, static_cast<int>(rowH)),
                       juce::Justification::centredLeft);
        }

        {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(geometry.toNearestInt());

            const float radius = 3.2f;
            const float intervalFontSize = rowH >= 28.0f ? 10.0f : 9.0f;
            const juce::Font intervalFont { juce::FontOptions(intervalFontSize) };

            lastHitTimeScratch.assign(lanesScratch.size(), -1.0);
            lastHitXScratch.assign(lanesScratch.size(), 0.0f);

            const auto drawArrow = [&](float fromX, float toX, bool pointsLeft, float y) {
                g.drawLine(fromX, y, toX, y, 1.2f);
                const float dir = pointsLeft ? 1.0f : -1.0f;
                g.drawLine(toX, y, toX + dir * 3.5f, y - 2.5f, 1.2f);
                g.drawLine(toX, y, toX + dir * 3.5f, y + 2.5f, 1.2f);
            };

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

                if (lastTime >= 0.0) {
                    const double deltaMs = hit.timeMs - lastTime;

                    if (deltaMs > 0.0 && lastX >= graphX + radius && x <= graphX + graphW - radius) {
                        const juce::String text = barsMode
                                                      ? juce::String(drumkick::formatNoteInterval(deltaMs, beatMsSafe))
                                                      : juce::String(drumkick::formatSecondsInterval(deltaMs));
                        const float textW = juce::GlyphArrangement::getStringWidth(intervalFont, text);
                        const float gap = x - lastX;
                        const float dotClear = radius + 4.0f;
                        const float minArrow = 7.0f;
                        const float labelPad = 5.0f;
                        const float need = textW + 2.0f * labelPad + 2.0f * minArrow + 2.0f * dotClear;

                        if (gap >= need) {
                            const float midX = (lastX + x) * 0.5f;
                            const float labelLeft = midX - textW * 0.5f;
                            const float labelRight = midX + textW * 0.5f;
                            const float leftArrowEnd = lastX + dotClear;
                            const float rightArrowEnd = x - dotClear;
                            const float leftArrowStart = labelLeft - labelPad;
                            const float rightArrowStart = labelRight + labelPad;

                            if (leftArrowStart - leftArrowEnd >= minArrow
                                && rightArrowEnd - rightArrowStart >= minArrow) {
                                g.setColour(juce::Colour(0xff9aa6ba));
                                drawArrow(leftArrowStart, leftArrowEnd, true, y);
                                drawArrow(rightArrowStart, rightArrowEnd, false, y);

                                g.setColour(juce::Colour(0xff15171c));
                                g.fillRect(juce::Rectangle<float>(labelLeft - 2.0f, y - 7.0f, textW + 4.0f, 14.0f));
                                g.setColour(juce::Colour(0xfff2f5fa));
                                g.setFont(intervalFont);
                                g.drawText(text, juce::roundToInt(labelLeft), juce::roundToInt(y - 7.0f),
                                           juce::jmax(1, juce::roundToInt(textW) + 1), 14,
                                           juce::Justification::centred);
                            }
                        }
                    }
                }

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

    void mouseDown(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();
        touches[id] = e.position;

        if (touches.size() == 1) {
            const int row = laneIndexAtY(e.position.y);

            if (e.position.x < getGeometry().getX() && row >= 0) {
                laneDragPointer = id;
                laneDragIndex = row;
                repaint();
                return;
            }

            dragStartX = dragLastX = e.position.x;
            didPan = false;
        }
        else if (touches.size() == 2) {
            laneDragPointer = -1;
            laneDragIndex = -1;
            beginPinch();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();
        touches[id] = e.position;

        if (id == laneDragPointer && touches.size() == 1) {
            const int row = laneIndexAtY(e.position.y);

            if (row >= 0 && row != laneDragIndex) {
                moveLane(laneDragIndex, row);
                laneDragIndex = row;
            }

            repaint();
            return;
        }

        if (touches.size() >= 2) {
            if (! pinching)
                beginPinch();

            updatePinch();
            return;
        }

        if (touches.size() != 1)
            return;

        if (pinching) {
            pinching = false;
            dragStartX = dragLastX = e.position.x;
            didPan = false;
        }

        const float dx = e.position.x - dragLastX;

        if (! didPan) {
            if (std::abs(e.position.x - dragStartX) < 6.0f)
                return;

            didPan = true;

            if (! paused.load(std::memory_order_relaxed))
                setPaused(true);
        }

        panByPixels(dx);
        dragLastX = e.position.x;
    }

    void mouseUp(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();

        if (id == laneDragPointer) {
            touches.erase(id);
            laneDragPointer = -1;
            laneDragIndex = -1;

            if (onLanesReordered)
                onLanesReordered();

            repaint();
            return;
        }

        touches.erase(id);

        if (touches.size() < 2)
            pinching = false;

        if (touches.size() == 1) {
            const auto& remaining = touches.begin()->second;
            dragStartX = dragLastX = remaining.x;
            didPan = false;
        }
        else if (touches.empty()) {
            didPan = false;
        }
    }

private:
    void tick(double frameMs) {
        if (paused.load(std::memory_order_relaxed))
            return;

        liveEndMs = frameMs;
        viewEndMs = liveEndMs;

        if (frameMs - lastPruneMs >= 500.0) {
            lastPruneMs = frameMs;
            pruneOldHits(frameMs - drumkick::bufferMs);
        }

        repaint();
    }

    void pruneOldHits(double cutoffMs) {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [cutoffMs](const Hit& hit) { return hit.timeMs < cutoffMs; }),
                   hits.end());
    }

   #if ! JUCE_ANDROID
    void timerCallback() override {
        tick(juce::Time::getMillisecondCounterHiRes());
    }
   #endif

    juce::Rectangle<float> getGeometry() const {
        constexpr float labelWidth = 118.0f;
        constexpr float topPad = 12.0f;
        constexpr float bottomPad = 20.0f;

        const float x = labelWidth + 8.0f;
        const float w = juce::jmax(10.0f, static_cast<float>(getWidth()) - x - 12.0f);
        const float h = juce::jmax(10.0f, static_cast<float>(getHeight()) - topPad - bottomPad);

        return { x, topPad, w, h };
    }

    float getMaxLaneHeightPx() const {
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const double dpi = display->dpi > 0.0 ? display->dpi : 96.0;
            const double scale = display->scale > 0.0 ? display->scale : 1.0;
            return static_cast<float>(8.0 * 0.7 * dpi / 25.4 / scale);
        }

        return 48.0f;
    }

    double xToTimeMs(float x) const {
        const auto geometry = getGeometry();
        const double fraction = (geometry.getRight() - static_cast<double>(x)) / geometry.getWidth();
        return viewEndMs - fraction * visibleMs;
    }

    int laneIndexAtY(float y) const {
        int count = 0;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            count = static_cast<int>(lanes.size());
        }

        if (count <= 0)
            return -1;

        const auto geometry = getGeometry();
        const float rowH = juce::jmin(geometry.getHeight() / static_cast<float>(count),
                                      getMaxLaneHeightPx());
        const float localY = y - geometry.getY();

        if (localY < 0.0f || localY >= rowH * static_cast<float>(count))
            return -1;

        return juce::jlimit(0, count - 1, static_cast<int>(localY / rowH));
    }

    void moveLane(int from, int to) {
        const juce::SpinLock::ScopedLockType lock(hitLock);

        if (from < 0 || to < 0 || from >= static_cast<int>(lanes.size())
            || to >= static_cast<int>(lanes.size()) || from == to)
            return;

        const int note = lanes[static_cast<size_t>(from)];
        lanes.erase(lanes.begin() + from);
        lanes.insert(lanes.begin() + to, note);
    }

    void beginPinch() {
        if (touches.size() < 2)
            return;

        auto it = touches.begin();
        const auto p1 = it->second;
        ++it;
        const auto p2 = it->second;

        pinchStartDist = juce::jmax(1.0f, p1.getDistanceFrom(p2));
        pinchStartVisibleMs = visibleMs;
        pinchStartViewEndMs = viewEndMs;
        pinchStartTimeMs = xToTimeMs((p1.x + p2.x) * 0.5f);
        pinching = true;
    }

    void updatePinch() {
        if (! pinching || touches.size() < 2)
            return;

        auto it = touches.begin();
        const auto p1 = it->second;
        ++it;
        const auto p2 = it->second;

        const float dist = juce::jmax(1.0f, p1.getDistanceFrom(p2));
        const double newVisible = drumkick::clampVisibleMs(pinchStartVisibleMs
                                                           * pinchStartDist / dist);
        double newEnd = liveEndMs;

        if (paused.load(std::memory_order_relaxed)) {
            newEnd = drumkick::zoomViewEndMs(pinchStartViewEndMs,
                                             pinchStartVisibleMs,
                                             newVisible,
                                             pinchStartTimeMs);
            newEnd = drumkick::clampViewEndMs(newEnd, newVisible, pausedEndMs);
        }

        visibleMs = newVisible;
        viewEndMs = newEnd;
        repaint();
    }

    void panByPixels(float dx) {
        const auto geometry = getGeometry();
        const double deltaMs = static_cast<double>(dx) / geometry.getWidth() * visibleMs;
        viewEndMs = drumkick::clampViewEndMs(viewEndMs - deltaMs, visibleMs, pausedEndMs);
        repaint();
    }

    juce::SpinLock hitLock;
    std::vector<Hit> hits;
    std::array<bool, 128> laneSeen {};
    std::vector<int> lanes;
    std::vector<Hit> visibleScratch;
    std::vector<int> lanesScratch;
    std::vector<double> lastHitTimeScratch;
    std::vector<float> lastHitXScratch;

    double viewEndMs = 0.0;
    double liveEndMs = 0.0;
    double pausedEndMs = 0.0;
    double visibleMs = drumkick::defaultVisibleMs;
    double lastPruneMs = 0.0;

    double gridOriginMs = 0.0;
    double beatMs = 500.0;
    int gridBeatsPerBar = drumkick::beatsPerBar;
    bool barsMode = true;

    std::atomic<bool> paused { false };

    std::map<int, juce::Point<float>> touches;
    float pinchStartDist = 1.0f;
    double pinchStartVisibleMs = drumkick::defaultVisibleMs;
    double pinchStartViewEndMs = 0.0;
    double pinchStartTimeMs = 0.0;
    bool pinching = false;

    float dragStartX = 0.0f;
    float dragLastX = 0.0f;
    bool didPan = false;
    int laneDragPointer = -1;
    int laneDragIndex = -1;

   #if JUCE_ANDROID
    std::unique_ptr<juce::VBlankAttachment> vblank;
   #endif
};

#if JUCE_ANDROID
namespace {
    juce::SpinLock androidMidiLock;
    juce::String androidMidiStatus { "No MIDI input - connect drumkit" };
    std::function<void(int, double)> androidHitCallback;

    juce::String getAndroidMidiStatus() {
        const juce::SpinLock::ScopedLockType lock(androidMidiLock);
        return androidMidiStatus;
    }
}

extern "C"
{
    JNIEXPORT void JNICALL Java_com_drumkick_app_AndroidMidi_nativeNoteOn (JNIEnv*, jclass, jint note, jint velocity) {
        juce::ignoreUnused(velocity);

        // The MIDI service's onSend timestamp is offset from the monotonic clock on this
        // device (hundreds of ms), so stamp at receipt instead.
        const double hitMs = juce::Time::getMillisecondCounterHiRes();

        const juce::SpinLock::ScopedLockType lock(androidMidiLock);

        if (androidHitCallback)
            androidHitCallback(static_cast<int>(note), hitMs);
    }

    JNIEXPORT void JNICALL Java_com_drumkick_app_AndroidMidi_nativeStatus (JNIEnv* env, jclass, jstring status) {
        if (status == nullptr)
            return;

        const char* utf = env->GetStringUTFChars(status, nullptr);

        if (utf != nullptr) {
            {
                const juce::SpinLock::ScopedLockType lock(androidMidiLock);
                androidMidiStatus = juce::String::fromUTF8(utf);
            }
            env->ReleaseStringUTFChars(status, utf);
        }
    }
}

namespace {
    void clearAndroidSavedMidiDevice() {
        if (auto* env = juce::getEnv()) {
            if (auto* cls = env->FindClass("com/drumkick/app/AndroidMidi")) {
                if (auto* method = env->GetStaticMethodID(cls, "clearSavedDevice", "()V"))
                    env->CallStaticVoidMethod(cls, method);

                env->DeleteLocalRef(cls);
            }
        }
    }
}
#endif

struct MetroState {
    std::atomic<float> bpm { 120.0f };
    std::atomic<bool> running { false };
    std::atomic<int> beat { -1 };
    std::atomic<double> lastBeatMs { 0.0 };
    std::atomic<double> beatPeriodMs { 500.0 };
    std::atomic<double> outputLatencyMs { 0.0 };
    std::atomic<double> runStartMs { 0.0 };
    std::atomic<int> beatsPerBar { drumkick::beatsPerBar };
};

class MainComponent : public juce::AudioAppComponent,
                      public juce::MidiInputCallback,
                      private juce::Timer
{
public:
    MainComponent() {
        timelineOriginRenderMs = juce::Time::getMillisecondCounterHiRes();
        gridOriginMs = timelineOriginRenderMs;

        settings = std::make_unique<juce::PropertiesFile>(makeSettingsOptions());

        const double savedBpm = juce::jlimit(40.0, 240.0, settings->getDoubleValue("bpm", 120.0));
        const int savedMeter = settings->getIntValue("meter", drumkick::beatsPerBar) == 3 ? 3 : drumkick::beatsPerBar;
        barsMode = settings->getBoolValue("bars", true);
        const double savedZoom = drumkick::clampVisibleMs(settings->getDoubleValue("zoom", drumkick::defaultVisibleMs));
        lastSavedZoom = savedZoom;

        const auto loadedLanes = drumkick::parseLanes(settings->getValue("lanes", "").toStdString());
        lastSavedLanes = loadedLanes;

        bpmLabel.setText("BPM", juce::dontSendNotification);
        bpmLabel.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(bpmLabel);

        bpmSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        bpmSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 24);
        bpmSlider.setRange(40.0, 240.0, 1.0);
        bpmSlider.setValue(savedBpm);
        metro.bpm.store(static_cast<float>(savedBpm), std::memory_order_relaxed);
        bpmSlider.onValueChange = [this] {
            metro.bpm.store(static_cast<float>(bpmSlider.getValue()), std::memory_order_relaxed);
            if (settings != nullptr)
                settings->setValue("bpm", bpmSlider.getValue());
            updateGraphGrid();
            if (graph.isPaused())
                graph.repaint();
        };
        bpmSlider.onDragEnd = [this] {
            if (settings != nullptr)
                settings->saveIfNeeded();
        };
        bpmSlider.setColour(juce::Slider::backgroundColourId, juce::Colour(0xff3c4454));
        bpmSlider.setColour(juce::Slider::trackColourId, juce::Colour(0xff4db8ff));
        bpmSlider.setColour(juce::Slider::thumbColourId, juce::Colour(0xff4db8ff));
        addAndMakeVisible(bpmSlider);

        metroButton.onClick = [this] { toggleMetronome(); };
        addAndMakeVisible(metroButton);

        pauseButton.setButtonText("Pause");
        pauseButton.onClick = [this] {
            graph.setPaused(! graph.isPaused());
        };
        addAndMakeVisible(pauseButton);

        graph.onPauseChanged = [this](bool pausedNow) { handlePauseChanged(pausedNow); };

        metro.beatsPerBar.store(savedMeter, std::memory_order_relaxed);
        meterButton.setButtonText(savedMeter == 4 ? "4/4" : "3/4");
        meterButton.onClick = [this] {
            const int newMeter = metro.beatsPerBar.load(std::memory_order_relaxed) == 4 ? 3 : 4;
            metro.beatsPerBar.store(newMeter, std::memory_order_relaxed);
            meterButton.setButtonText(newMeter == 4 ? "4/4" : "3/4");
            if (settings != nullptr) {
                settings->setValue("meter", newMeter);
                settings->saveIfNeeded();
            }
            repaint(beatArea);
            updateGraphGrid();
            if (graph.isPaused())
                graph.repaint();
        };
        addAndMakeVisible(meterButton);

        axisButton.setButtonText(barsMode ? "Bars" : "Secs");
        axisButton.onClick = [this] {
            barsMode = ! barsMode;
            axisButton.setButtonText(barsMode ? "Bars" : "Secs");
            if (settings != nullptr) {
                settings->setValue("bars", barsMode);
                settings->saveIfNeeded();
            }
            updateGraphGrid();
            graph.repaint();
        };
        addAndMakeVisible(axisButton);

        resetButton.setButtonText("Reset");
        resetButton.onClick = [this] { resetSettings(); };
        addAndMakeVisible(resetButton);

        statusLabel.setFont(juce::FontOptions(12.0f));
        statusLabel.setColour(juce::Label::textColourId, juce::Colour(0xff9aa3b2));
        statusLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(statusLabel);

        timingLabel.setFont(juce::FontOptions(12.0f));
        timingLabel.setColour(juce::Label::textColourId, juce::Colour(0xff9aa3b2));
        timingLabel.setJustificationType(juce::Justification::centredRight);
        timingLabel.setText("Metronome timing: stopped", juce::dontSendNotification);
        addAndMakeVisible(timingLabel);

        addAndMakeVisible(graph);
        graph.setVisibleMs(savedZoom);
        graph.setLanes(loadedLanes);
        graph.onLanesReordered = [this] {
            const auto lanes = graph.getLanes();
            lastSavedLanes = lanes;

            if (settings != nullptr) {
                settings->setValue("lanes", juce::String(drumkick::serializeLanes(lanes)));
                settings->saveIfNeeded();
            }
        };

        versionLabel.setText("v" JUCE_APPLICATION_VERSION_STRING, juce::dontSendNotification);
        versionLabel.setFont(juce::FontOptions(11.0f));
        versionLabel.setColour(juce::Label::textColourId, juce::Colour(0xff6b7382));
        versionLabel.setJustificationType(juce::Justification::centredRight);
        versionLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(versionLabel);

       #if JUCE_ANDROID
        {
            const juce::SpinLock::ScopedLockType lock(androidMidiLock);
            androidHitCallback = [this](int note, double timeMs) { recordHit(note, timeMs); };
        }
        statusLabel.setText(getAndroidMidiStatus(), juce::dontSendNotification);
       #else
        refreshMidiInputs();
       #endif

        setSize(1100, 620);
        setAudioChannels(0, 2);
        startTimerHz(30);
    }

    ~MainComponent() override {
        stopTimer();
       #if JUCE_ANDROID
        {
            const juce::SpinLock::ScopedLockType lock(androidMidiLock);
            androidHitCallback = nullptr;
        }
       #endif
        if (settings != nullptr)
            settings->saveIfNeeded();
        for (auto& open : midiInputs)
            open.input->stop();
        midiInputs.clear();
        shutdownAudio();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff1b1e24));

        const bool running = metro.running.load(std::memory_order_relaxed);
        const int beat = metro.beat.load(std::memory_order_relaxed);
        const double audibleBeatMs = metro.lastBeatMs.load(std::memory_order_relaxed)
                                     + metro.outputLatencyMs.load(std::memory_order_relaxed);
        const double sinceBeat = juce::Time::getMillisecondCounterHiRes() - audibleBeatMs;
        const float pulse = (running && sinceBeat >= 0.0 && sinceBeat < 120.0)
                                ? static_cast<float>(1.0 - sinceBeat / 120.0)
                                : 0.0f;

        const int count = juce::jmax(1, metro.beatsPerBar.load(std::memory_order_relaxed));
        const float diameter = 18.0f;
        const float gap = 8.0f;
        const float totalW = count * diameter + (count - 1) * gap;
        float x = static_cast<float>(beatArea.getCentreX()) - totalW * 0.5f;
        const float y = static_cast<float>(beatArea.getCentreY()) - diameter * 0.5f;

        for (int i = 0; i < count; ++i) {
            const bool active = running && beat == i;
            auto colour = active ? juce::Colour(0xffffb84d) : juce::Colour(0xff353b47);
            if (active && i == 0)
                colour = juce::Colour(0xffff6b4d);
            if (active)
                colour = colour.brighter(0.6f * pulse);

            g.setColour(colour);
            g.fillEllipse(x, y, diameter, diameter);
            x += diameter + gap;
        }
    }

    void resized() override {
        auto area = getLocalBounds().reduced(12);

        auto top = area.removeFromTop(48);
        const int sliderWidth = juce::jlimit(118, 340, top.getWidth() - 514);
        bpmLabel.setBounds(top.removeFromLeft(34));

        auto sliderArea = top.removeFromLeft(sliderWidth);
        sliderArea.setX(sliderArea.getX() - 10);
        sliderArea.setWidth(sliderArea.getWidth() + 10);
        bpmSlider.setBounds(sliderArea.reduced(0, 8));

        top.removeFromLeft(8);
        metroButton.setBounds(top.removeFromLeft(64).reduced(0, 8));
        top.removeFromLeft(4);
        beatArea = top.removeFromLeft(100);
        top.removeFromLeft(6);
        pauseButton.setBounds(top.removeFromLeft(76).reduced(0, 8));
        top.removeFromLeft(6);
        meterButton.setBounds(top.removeFromLeft(48).reduced(0, 8));
        top.removeFromLeft(6);
        axisButton.setBounds(top.removeFromLeft(52).reduced(0, 8));
        top.removeFromLeft(6);
        versionLabel.setBounds(top.removeFromLeft(42));
        top.removeFromLeft(6);
        resetButton.setBounds(top.removeFromLeft(56).reduced(0, 8));

        auto info = area.removeFromTop(20);
        const int timingWidth = juce::jmin(360, info.getWidth());
        timingLabel.setBounds(info.removeFromRight(timingWidth));
        statusLabel.setBounds(info);

        area.removeFromTop(4);
        graph.setBounds(area);
    }

    void prepareToPlay(int, double sampleRate) override {
        scheduler.sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        scheduler.reset();
        metro.beat.store(-1, std::memory_order_relaxed);
        metro.lastBeatMs.store(0.0, std::memory_order_relaxed);
        metro.runStartMs.store(0.0, std::memory_order_relaxed);
        restartFlag.store(true, std::memory_order_relaxed);
        resetClick();
    }

    void releaseResources() override {}

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override {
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

    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override {
        if (message.isNoteOn())
            recordHit(message.getNoteNumber(), juce::Time::getMillisecondCounterHiRes());
    }

private:
    void recordHit(int note, double hitMs) {
        if (graph.isPaused())
            return;

        graph.addHit(note, hitMs);

        if (! metro.running.load(std::memory_order_relaxed))
            return;

        const double beatRef = metro.lastBeatMs.load(std::memory_order_relaxed);
        const double period = metro.beatPeriodMs.load(std::memory_order_relaxed);
        const double latency = metro.outputLatencyMs.load(std::memory_order_relaxed);

        if (beatRef <= 0.0 || period <= 0.0)
            return;

        const double offset = drumkick::nearestBeatOffsetMs(hitMs, beatRef + latency, period);
        const juce::SpinLock::ScopedLockType lock(timingLock);
        timing.add(offset);
    }

    void resetClick() {
        clickSamplesLeft = 0;
        clickSamplesTotal = 1;
        clickPhase = 0.0f;
        clickFreq = 1100.0f;
    }

    void updatePauseButton() {
        const auto text = graph.isPaused() ? juce::String("Resume") : juce::String("Pause");
        if (pauseButton.getButtonText() != text)
            pauseButton.setButtonText(text);
    }

    void setMetronomeRunning(bool shouldRun) {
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

        {
            const juce::SpinLock::ScopedLockType lock(timingLock);
            timing.reset();
        }
        repaint();
    }

    void toggleMetronome() {
        if (graph.isPaused())
            return;

        setMetronomeRunning(! metro.running.load(std::memory_order_relaxed));
    }

    void handlePauseChanged(bool pausedNow) {
        if (pausedNow) {
            metronomeWasRunningBeforePause = metro.running.load(std::memory_order_relaxed);

            if (metronomeWasRunningBeforePause)
                setMetronomeRunning(false);
        }
        else {
            if (metronomeWasRunningBeforePause)
                setMetronomeRunning(true);

            metronomeWasRunningBeforePause = false;
        }

        updatePauseButton();
    }

    struct OpenMidiInput {
        juce::String identifier;
        juce::String name;
        std::unique_ptr<juce::MidiInput> input;
    };

    void refreshMidiInputs() {
        const auto devices = juce::MidiInput::getAvailableDevices();

        for (auto it = midiInputs.begin(); it != midiInputs.end();) {
            const bool stillPresent = std::any_of(devices.begin(), devices.end(),
                [&](const juce::MidiDeviceInfo& d) { return d.identifier == it->identifier; });
            if (! stillPresent) {
                it->input->stop();
                it = midiInputs.erase(it);
            }
            else {
                ++it;
            }
        }

        for (const auto& device : devices) {
            const bool alreadyOpen = std::any_of(midiInputs.begin(), midiInputs.end(),
                [&](const OpenMidiInput& open) { return open.identifier == device.identifier; });
            if (alreadyOpen)
                continue;

            if (auto input = juce::MidiInput::openDevice(device.identifier, this)) {
                input->start();
                midiInputs.push_back({ device.identifier, device.name, std::move(input) });
            }
        }

        juce::StringArray names;
        for (const auto& open : midiInputs)
            names.add(open.name);

        const auto text = names.isEmpty()
                              ? juce::String("No MIDI input - connect drumkit")
                              : juce::String("MIDI: ") + names.joinIntoString(", ");
        if (statusLabel.getText() != text)
            statusLabel.setText(text, juce::dontSendNotification);
    }

    void timerCallback() override {
        double latencyMs = 0.0;

        if (auto* device = deviceManager.getCurrentAudioDevice()) {
            const double sampleRate = device->getCurrentSampleRate();
            const int latencySamples = device->getOutputLatencyInSamples();

            if (sampleRate > 0.0 && latencySamples > 0)
                latencyMs = juce::jlimit(0.0, 500.0, 1000.0 * latencySamples / sampleRate);
        }

        metro.outputLatencyMs.store(latencyMs, std::memory_order_relaxed);
        currentLatencyMs = latencyMs;

        const double runStart = metro.runStartMs.load(std::memory_order_relaxed);
        if (runStart > 0.0 && runStart != lastRunStartSeen) {
            lastRunStartSeen = runStart;
            timelineOriginRenderMs = runStart;
            gridOriginMs = runStart + latencyMs;
        }

        updateGraphGrid();

        repaint(beatArea);
        updatePauseButton();

        const double zoomNow = graph.getVisibleMs();
        if (std::abs(zoomNow - lastSavedZoom) > 0.5) {
            lastSavedZoom = zoomNow;
            if (settings != nullptr)
                settings->setValue("zoom", zoomNow);
        }

        const auto lanesNow = graph.getLanes();
        if (lanesNow != lastSavedLanes) {
            lastSavedLanes = lanesNow;

            if (settings != nullptr)
                settings->setValue("lanes", juce::String(drumkick::serializeLanes(lanesNow)));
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

    void resetSettings() {
        bpmSlider.setValue(120.0);
        metro.beatsPerBar.store(drumkick::beatsPerBar, std::memory_order_relaxed);
        meterButton.setButtonText("4/4");
        barsMode = true;
        axisButton.setButtonText("Bars");
        graph.setVisibleMs(drumkick::defaultVisibleMs);
        graph.setLanes({});
        lastSavedZoom = drumkick::defaultVisibleMs;
        lastSavedLanes.clear();

        if (settings != nullptr) {
            settings->setValue("bpm", 120.0);
            settings->setValue("meter", drumkick::beatsPerBar);
            settings->setValue("bars", true);
            settings->setValue("zoom", drumkick::defaultVisibleMs);
            settings->removeValue("lanes");
            settings->saveIfNeeded();
        }

       #if JUCE_ANDROID
        clearAndroidSavedMidiDevice();
       #endif

        updateGraphGrid();
        repaint(beatArea);
        graph.repaint();
    }

    void updateGraphGrid() {
        const double bpm = juce::jlimit(20.0, 400.0, static_cast<double>(bpmSlider.getValue()));
        const double beatMs = 60000.0 / bpm;
        graph.setGrid(gridOriginMs,
                      beatMs,
                      metro.beatsPerBar.load(std::memory_order_relaxed),
                      barsMode);
    }

    std::unique_ptr<juce::PropertiesFile> settings;
    HitGraph graph;
    juce::Label versionLabel;
    juce::Label bpmLabel;
    juce::Slider bpmSlider;
    MetronomeButton metroButton;
    juce::TextButton pauseButton;
    juce::TextButton meterButton;
    juce::TextButton axisButton;
    juce::TextButton resetButton;
    juce::Label statusLabel;
    juce::Label timingLabel;
    juce::Rectangle<int> beatArea;
    int midiRefreshCountdown = 30;

    double timelineOriginRenderMs = 0.0;
    double gridOriginMs = 0.0;
    double lastRunStartSeen = 0.0;
    double currentLatencyMs = 0.0;
    double lastSavedZoom = drumkick::defaultVisibleMs;
    std::vector<int> lastSavedLanes;
    bool barsMode = true;
    bool metronomeWasRunningBeforePause = false;

    MetroState metro;
    std::atomic<bool> restartFlag { true };
    drumkick::BeatScheduler scheduler;

    juce::SpinLock timingLock;
    drumkick::TimingStats timing;

    float clickPhase = 0.0f;
    float clickFreq = 1100.0f;
    int clickSamplesLeft = 0;
    int clickSamplesTotal = 1;

    std::vector<OpenMidiInput> midiInputs;
};


class DrumKickApplication : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "DrumKick"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String&) override {
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override {
        quit();
    }

    class MainWindow : public juce::DocumentWindow {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name, juce::Colour(0xff1b1e24), DocumentWindow::allButtons) {
           #if JUCE_ANDROID
            setFullScreen(true);
           #else
            setUsingNativeTitleBar(true);
           #endif
            setContentOwned(new MainComponent(), true);
            setResizable(true, true);
            setResizeLimits(720, 420, 2600, 1600);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        void closeButtonPressed() override {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(DrumKickApplication)
