// Shared timeline grid rendering and pan/zoom/tap graph base component.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "DrumLogic.h"

struct TimelineGridConfig {
    double originMs = 0.0;
    double beatMs = 500.0;
    int beatsPerBar = drumkick::beatsPerBar;
    bool barsMode = true;
};

inline void drawTimelineGrid(juce::Graphics& g, const juce::Rectangle<float>& geometry, float axisY,
                      double viewEndMs, double visibleMs, const TimelineGridConfig& grid) {
    const float graphX = geometry.getX();
    const float graphW = geometry.getWidth();
    const float graphTop = geometry.getY();
    const double leftTime = viewEndMs - visibleMs;
    const double rightTime = viewEndMs;
    const double beatMsSafe = juce::jmax(1.0, grid.beatMs);
    const int beatsPerBarSafe = juce::jmax(1, grid.beatsPerBar);
    const int lineTop = juce::roundToInt(graphTop);
    const int lineBottom = juce::roundToInt(axisY);

    const auto colourBarLine = juce::Colour(0xff5f6b82);
    const auto colourQuarterLine = juce::Colour(0xff3c4454);
    const auto colourEighthLine = juce::Colour(0xff2a303b);
    const auto colourSixteenthLine = juce::Colour(0xff232832);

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
        if (x < graphX || x > graphX + graphW)
            return;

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

    const double sixteenthMs = beatMsSafe * 0.25;
    const double sixteenthPixelSpacing = sixteenthMs / visibleMs * graphW;
    if (sixteenthPixelSpacing >= 8.0) {
        const long long firstSixteenth = static_cast<long long>(
            std::floor((leftTime - grid.originMs) / sixteenthMs));
        const long long lastSixteenth = static_cast<long long>(
            std::floor((rightTime - grid.originMs) / sixteenthMs));

        if (lastSixteenth - firstSixteenth <= 8000) {
            for (long long k = firstSixteenth; k <= lastSixteenth; ++k) {
                if ((k & 1LL) == 0)
                    continue;

                const double t = grid.originMs + static_cast<double>(k) * sixteenthMs;
                drawDottedLine(drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW),
                               colourSixteenthLine);
            }
        }
    }

    const double eighthMs = beatMsSafe * 0.5;
    const double eighthPixelSpacing = eighthMs / visibleMs * graphW;
    if (eighthPixelSpacing >= 8.0) {
        const long long firstEighth = static_cast<long long>(
            std::floor((leftTime - grid.originMs) / eighthMs));
        const long long lastEighth = static_cast<long long>(
            std::floor((rightTime - grid.originMs) / eighthMs));

        if (lastEighth - firstEighth <= 4000) {
            for (long long k = firstEighth; k <= lastEighth; ++k) {
                if ((k & 1LL) == 0)
                    continue;

                const double t = grid.originMs + static_cast<double>(k) * eighthMs;
                drawDottedLine(drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW),
                               colourEighthLine);
            }
        }
    }

    const double beatPixelSpacing = beatMsSafe / visibleMs * graphW;
    if (beatPixelSpacing >= 4.0) {
        const long long firstBeat = static_cast<long long>(
            std::floor((leftTime - grid.originMs) / beatMsSafe));
        const long long lastBeat = static_cast<long long>(
            std::floor((rightTime - grid.originMs) / beatMsSafe));

        if (lastBeat - firstBeat <= 4000) {
            for (long long k = firstBeat; k <= lastBeat; ++k) {
                const long long inBar = ((k % beatsPerBarSafe) + beatsPerBarSafe) % beatsPerBarSafe;
                if (grid.barsMode && inBar == 0)
                    continue;

                const double t = grid.originMs + static_cast<double>(k) * beatMsSafe;
                drawSolidLine(drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW),
                              colourQuarterLine);
            }
        }
    }

    if (grid.barsMode) {
        const double barMs = beatMsSafe * beatsPerBarSafe;
        const double barPixels = barMs / visibleMs * graphW;
        const int labelStep = barPixels >= 44.0
                                  ? 1
                                  : static_cast<int>(std::ceil(44.0 / juce::jmax(1.0, barPixels)));

        const long long firstBar = static_cast<long long>(
            std::floor((leftTime - grid.originMs) / barMs));
        const long long lastBar = static_cast<long long>(
            std::floor((rightTime - grid.originMs) / barMs));

        if (lastBar - firstBar <= 2000) {
            for (long long b = firstBar; b <= lastBar; ++b) {
                const double t = grid.originMs + static_cast<double>(b) * barMs;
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
            std::floor((leftTime - grid.originMs) / tickMs));
        const long long lastTick = static_cast<long long>(
            std::floor((rightTime - grid.originMs) / tickMs));

        if (lastTick - firstTick <= 2000) {
            for (long long k = firstTick; k <= lastTick; ++k) {
                const double t = grid.originMs + static_cast<double>(k) * tickMs;
                const float x = drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW);
                drawSolidLine(x, colourBarLine);

                if (((k % labelStep) + labelStep) % labelStep == 0) {
                    const double seconds = static_cast<double>(k) * tickMs / 1000.0;
                    drawLabel(x, juce::String(seconds, decimals) + "s", juce::Colour(0xffe6eaf0));
                }
            }
        }
    }
}

class TimelineGraphComponent : public juce::Component
{
public:
    double getVisibleMs() const { return visibleMs; }

    void setVisibleMs(double ms) {
        visibleMs = clampVisibleForComponent(ms);
        viewEndMs = isViewFixed() ? constrainViewEnd(viewEndMs, visibleMs) : getLiveViewEndMs();
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();
        touches[id] = e.position;

        if (handleMouseDownCustom(e))
            return;

        if (touches.size() == 1) {
            dragStartX = dragLastX = e.position.x;
            didPan = false;
            tapPointer = id;
            tapStartPos = e.position;
            tapMoved = false;
        }
        else if (touches.size() == 2) {
            tapPointer = -1;
            tapMoved = true;
            beginPinch();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();
        touches[id] = e.position;

        if (id == tapPointer && e.position.getDistanceFrom(tapStartPos) > 8.0f)
            tapMoved = true;

        if (handleMouseDragCustom(e))
            return;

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
            onPanStarted();
        }

        panByPixels(dx);
        dragLastX = e.position.x;
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (handleMouseUpCustom(e))
            return;

        const int id = e.source.getIndex();
        const bool wasTap = id == tapPointer && ! tapMoved && ! didPan && touches.size() == 1;

        if (id == tapPointer)
            tapPointer = -1;

        touches.erase(id);

        if (wasTap) {
            didPan = false;
            pinching = false;
            handleGraphTap(e.position);
            return;
        }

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

protected:
    virtual juce::Rectangle<float> getGeometry() const = 0;
    virtual double clampVisibleForComponent(double ms) const = 0;
    virtual double constrainViewEnd(double endMs, double visible) const = 0;
    virtual bool isViewFixed() const = 0;
    virtual double getLiveViewEndMs() const = 0;
    virtual void handleGraphTap(const juce::Point<float>& pos) = 0;
    virtual bool handleMouseDownCustom(const juce::MouseEvent&) { return false; }
    virtual bool handleMouseDragCustom(const juce::MouseEvent&) { return false; }
    virtual bool handleMouseUpCustom(const juce::MouseEvent&) { return false; }
    virtual void onPanStarted() {}

    double xToTimeMs(float x) const {
        const auto geometry = getGeometry();
        const double fraction = (geometry.getRight() - static_cast<double>(x)) / geometry.getWidth();
        return viewEndMs - fraction * visibleMs;
    }

    void panByPixels(float dx) {
        const auto geometry = getGeometry();
        const double deltaMs = static_cast<double>(dx) / geometry.getWidth() * visibleMs;
        viewEndMs = constrainViewEnd(viewEndMs - deltaMs, visibleMs);
        repaint();
    }

    double viewEndMs = 0.0;
    double liveEndMs = 0.0;
    double stoppedEndMs = 0.0;
    double visibleMs = drumkick::defaultVisibleMs;

    std::map<int, juce::Point<float>> touches;
    float pinchStartDist = 1.0f;
    double pinchStartVisibleMs = drumkick::defaultVisibleMs;
    double pinchStartViewEndMs = 0.0;
    double pinchStartTimeMs = 0.0;
    bool pinching = false;

    float dragStartX = 0.0f;
    float dragLastX = 0.0f;
    bool didPan = false;
    bool tapMoved = false;
    int tapPointer = -1;
    juce::Point<float> tapStartPos;

private:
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
        const double newVisible = clampVisibleForComponent(pinchStartVisibleMs
                                                           * pinchStartDist / dist);
        double newEnd = getLiveViewEndMs();

        if (isViewFixed()) {
            newEnd = drumkick::zoomViewEndMs(pinchStartViewEndMs,
                                             pinchStartVisibleMs,
                                             newVisible,
                                             pinchStartTimeMs);
            newEnd = constrainViewEnd(newEnd, newVisible);
        }

        visibleMs = newVisible;
        viewEndMs = newEnd;
        repaint();
    }
};
