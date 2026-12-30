// Shared timeline grid rendering and pan/zoom/tap graph base component.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "DrumLogic.h"

struct TimelineGridConfig {
    double originMs = 0.0;
    double beatMs = 500.0;
    int beatsPerBar = drumkick::beatsPerBar;
    bool barsMode = true;
    int subdivisionsPerBeat = 4;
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

    const auto firstIndex = [&](double step) {
        return static_cast<long long>(std::floor((leftTime - grid.originMs) / step));
    };
    const auto lastIndex = [&](double step) {
        return static_cast<long long>(std::floor((rightTime - grid.originMs) / step));
    };
    const auto timeAt = [&](long long index, double step) {
        return grid.originMs + static_cast<double>(index) * step;
    };
    const auto xForTime = [&](double t) {
        return drumkick::timeToX(t, viewEndMs, visibleMs, graphX, graphW);
    };
    const auto labelStepFor = [](double pixels) {
        return pixels >= 44.0 ? 1 : static_cast<int>(std::ceil(44.0 / juce::jmax(1.0, pixels)));
    };

    if (grid.subdivisionsPerBeat == 4) {
        const double sixteenthMs = beatMsSafe * 0.25;
        if (sixteenthMs / visibleMs * graphW >= 8.0) {
            const long long first = firstIndex(sixteenthMs);
            const long long last = lastIndex(sixteenthMs);

            if (last - first <= 8000) {
                for (long long k = first; k <= last; ++k) {
                    if ((k & 1LL) == 0)
                        continue; // Even lines coincide with the stronger 1/8 grid.

                    drawDottedLine(xForTime(timeAt(k, sixteenthMs)), colourSixteenthLine);
                }
            }
        }

        const double eighthMs = beatMsSafe * 0.5;
        if (eighthMs / visibleMs * graphW >= 8.0) {
            const long long first = firstIndex(eighthMs);
            const long long last = lastIndex(eighthMs);

            if (last - first <= 4000) {
                for (long long k = first; k <= last; ++k) {
                    if ((k & 1LL) == 0)
                        continue; // Even lines coincide with beats.

                    drawDottedLine(xForTime(timeAt(k, eighthMs)), colourEighthLine);
                }
            }
        }
    }
    else if (grid.subdivisionsPerBeat == 3) {
        const double tripletMs = beatMsSafe / 3.0;
        if (tripletMs / visibleMs * graphW >= 8.0) {
            const long long first = firstIndex(tripletMs);
            const long long last = lastIndex(tripletMs);

            if (last - first <= 8000) {
                for (long long k = first; k <= last; ++k) {
                    if (k % 3 == 0)
                        continue; // Beat lines are drawn separately.

                    drawDottedLine(xForTime(timeAt(k, tripletMs)), colourEighthLine);
                }
            }
        }
    }

    if (beatMsSafe / visibleMs * graphW >= 4.0) {
        const long long first = firstIndex(beatMsSafe);
        const long long last = lastIndex(beatMsSafe);

        if (last - first <= 4000) {
            for (long long k = first; k <= last; ++k) {
                const long long inBar = ((k % beatsPerBarSafe) + beatsPerBarSafe) % beatsPerBarSafe;
                if (grid.barsMode && inBar == 0)
                    continue;

                drawSolidLine(xForTime(timeAt(k, beatMsSafe)), colourQuarterLine);
            }
        }
    }

    if (grid.barsMode) {
        const double barMs = beatMsSafe * beatsPerBarSafe;
        const int labelStep = labelStepFor(barMs / visibleMs * graphW);
        const long long first = firstIndex(barMs);
        const long long last = lastIndex(barMs);

        if (last - first <= 2000) {
            for (long long b = first; b <= last; ++b) {
                const float x = xForTime(timeAt(b, barMs));
                drawSolidLine(x, colourBarLine);

                if (((b % labelStep) + labelStep) % labelStep == 0)
                    drawLabel(x, juce::String(drumkick::displayBarNumber(b)),
                              juce::Colour(0xffe6eaf0));
            }
        }
    }
    else {
        const double tickMs = drumkick::niceTickMs(visibleMs);
        const int labelStep = labelStepFor(tickMs / visibleMs * graphW);
        const int decimals = tickMs >= 1000.0
                                 ? 0
                                 : (tickMs >= 100.0 && std::fmod(tickMs, 100.0) == 0.0 ? 1 : 2);
        const long long first = firstIndex(tickMs);
        const long long last = lastIndex(tickMs);

        if (last - first <= 2000) {
            for (long long k = first; k <= last; ++k) {
                const float x = xForTime(timeAt(k, tickMs));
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
        // Touches are keyed by pointer index so multi-touch (pinch) can be
        // tracked independently of the mouse emulation source.
        const int id = e.source.getIndex();
        touches[id] = e.position;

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
            // Horizontal movement below 6px stays a tap, so small finger jitter
            // still places markers instead of panning.
            if (std::abs(e.position.x - dragStartX) < 6.0f)
                return;

            if (! canPan())
                return;

            didPan = true;
        }

        panByPixels(dx);
        dragLastX = e.position.x;
    }

    void mouseMagnify(const juce::MouseEvent& e, float scaleFactor) override {
        if (scaleFactor > 0.0f)
            zoomByFactor(e.position.x, 1.0 / static_cast<double>(scaleFactor));
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if ((e.mods.isCtrlDown() || e.mods.isCommandDown()) && wheel.deltaY != 0.0f)
            zoomByFactor(e.position.x, std::exp(-static_cast<double>(wheel.deltaY) * 0.5));
    }

    void mouseUp(const juce::MouseEvent& e) override {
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
    virtual bool canPan() const { return true; }

    double xToTimeMs(float x) const {
        const auto geometry = getGeometry();
        const double fraction = (geometry.getRight() - static_cast<double>(x)) / geometry.getWidth();
        return viewEndMs - fraction * visibleMs;
    }

    void panByPixels(float dx) {
        // Dragging right moves content left, revealing earlier times, hence the
        // subtraction from viewEndMs.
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
    void zoomByFactor(float x, double visibleScale) {
        const double newVisible = clampVisibleForComponent(visibleMs * visibleScale);
        double newEnd = getLiveViewEndMs();

        if (isViewFixed()) {
            newEnd = drumkick::zoomViewEndMs(viewEndMs, visibleMs, newVisible,
                                             xToTimeMs(x));
            newEnd = constrainViewEnd(newEnd, newVisible);
        }

        visibleMs = newVisible;
        viewEndMs = newEnd;
        repaint();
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
        const double newVisible = clampVisibleForComponent(pinchStartVisibleMs
                                                           * pinchStartDist / dist);
        double newEnd = getLiveViewEndMs();

        if (isViewFixed()) {
            // Frozen view: keep the time under the initial pinch midpoint at
            // the same screen x while the window scales. A running view instead
            // stays centered on the live cursor (getLiveViewEndMs()).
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
