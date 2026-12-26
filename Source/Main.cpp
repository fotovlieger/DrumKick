#include <juce_audio_utils/juce_audio_utils.h>

#include "DrumLogic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <vector>

#if JUCE_ANDROID
 #include <jni.h>
 #include <juce_core/native/juce_JNIHelpers_android.h>
#endif

#ifndef JUCE_APPLICATION_VERSION_STRING
 #define JUCE_APPLICATION_VERSION_STRING "0.1.19"
#endif

namespace {
    juce::Colour noteColour(int note) {
        if (note == 35 || note == 36) return juce::Colour(0xffff4d4d);        // kick
        if (note == 23 || note == 37 || note == 38 || note == 39 || note == 40)
            return juce::Colour(0xffff9e2e);                                  // snare
        if (note == 22 || note == 26 || note == 42 || note == 44 || note == 46)
            return juce::Colour(0xffffe04d);                                  // hi-hat
        if (note == 41 || note == 43 || note == 45 || note == 47 || note == 48
            || note == 50 || note == 58)
            return juce::Colour(0xff4db8ff);                                  // toms
        if (note == 49 || note == 51 || note == 52 || note == 53 || note == 54
            || note == 55 || note == 56 || note == 57 || note == 59)
            return juce::Colour(0xffb07dff);                                  // cymbals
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

    class HamburgerButton : public juce::Button {
    public:
        HamburgerButton() : juce::Button("Options") {}

        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override {
            const auto bounds = getLocalBounds().toFloat().reduced(0.0f, 2.0f);
            auto background = juce::Colour(0xff242832);

            if (shouldDrawButtonAsDown)
                background = background.brighter(0.15f);
            else if (shouldDrawButtonAsHighlighted)
                background = background.brighter(0.08f);

            g.setColour(background);
            g.fillRoundedRectangle(bounds, 4.0f);
            g.setColour(juce::Colour(0xff8b93a3));
            g.drawRoundedRectangle(bounds, 4.0f, 1.2f);

            const float cx = bounds.getCentreX();
            const float cy = bounds.getCentreY();
            const float halfW = juce::jmin(bounds.getWidth() * 0.30f, 9.0f);
            const float gap = juce::jmax(3.0f, bounds.getHeight() * 0.14f);
            g.setColour(juce::Colour(0xffc3c9d4));

            for (int i = -1; i <= 1; ++i) {
                const float y = cy + static_cast<float>(i) * gap;
                g.drawLine(cx - halfW, y, cx + halfW, y, 1.8f);
            }
        }
    };

    class OptionsDialog : public juce::Component {
    public:
        OptionsDialog(juce::TextButton& meter, juce::TextButton& axis, juce::TextButton& reset)
            : meterButton(meter), axisButton(axis), resetButton(reset) {
            addAndMakeVisible(meterButton);
            addAndMakeVisible(axisButton);
            addAndMakeVisible(resetButton);
            closeButton.setButtonText("Close");
            closeButton.onClick = [this] { close(); };
            addAndMakeVisible(closeButton);
        }

        void open(juce::Component& owner) {
            setBounds(owner.getLocalBounds());
            setVisible(true);
            toFront(true);
            juce::Component::SafePointer<OptionsDialog> safeThis(this);
            enterModalState(true,
                            juce::ModalCallbackFunction::create([safeThis](int) {
                                if (safeThis != nullptr)
                                    safeThis->setVisible(false);
                            }),
                            false);
        }

        void close() {
            exitModalState(0);
            setVisible(false);
        }

        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colours::black.withAlpha(0.55f));
            g.setColour(juce::Colour(0xff1f232b));
            g.fillRoundedRectangle(panel.toFloat(), 8.0f);
            g.setColour(juce::Colour(0xff3c4454));
            g.drawRoundedRectangle(panel.toFloat().reduced(0.5f), 8.0f, 1.0f);
            g.setColour(juce::Colour(0xffe6eaf0));
            g.setFont(17.0f);
            g.drawText("Options", titleArea, juce::Justification::centredLeft);
        }

        void resized() override {
            const int panelWidth = juce::jmin(juce::jmax(240, getWidth() - 40), 360);
            panel = getLocalBounds().withSizeKeepingCentre(panelWidth, 264);
            auto area = panel.reduced(18);
            titleArea = area.removeFromTop(28);
            area.removeFromTop(8);

            const auto place = [&area](juce::Component& component) {
                component.setBounds(area.removeFromTop(40).reduced(0, 2));
                area.removeFromTop(8);
            };

            place(meterButton);
            place(axisButton);
            place(resetButton);
            place(closeButton);
        }

        void mouseDown(const juce::MouseEvent& e) override {
            if (! panel.contains(e.getPosition()))
                close();
        }

    private:
        juce::TextButton& meterButton;
        juce::TextButton& axisButton;
        juce::TextButton& resetButton;
        juce::TextButton closeButton;
        juce::Rectangle<int> panel;
        juce::Rectangle<int> titleArea;
    };

    float maxLaneHeightPx() {
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const double dpi = display->dpi > 0.0 ? display->dpi : 96.0;
            const double scale = display->scale > 0.0 ? display->scale : 1.0;
            return static_cast<float>(8.0 * 0.7 * dpi / 25.4 / scale);
        }

        return 48.0f;
    }

    juce::Rectangle<float> graphGeometryFor(const juce::Rectangle<int>& graphBounds) {
        constexpr float labelWidth = 118.0f;
        constexpr float topPad = 12.0f;
        constexpr float bottomPad = 38.0f;

        const float x = static_cast<float>(graphBounds.getX()) + labelWidth + 8.0f;
        const float w = juce::jmax(10.0f, static_cast<float>(graphBounds.getWidth()) - labelWidth - 8.0f - 12.0f);
        const float h = juce::jmax(10.0f, static_cast<float>(graphBounds.getHeight()) - topPad - bottomPad);
        return { x, static_cast<float>(graphBounds.getY()) + topPad, w, h };
    }

    float graphRowHeightFor(float graphHeight, int laneCount) {
        if (laneCount <= 0)
            return 0.0f;

        return juce::jmin(graphHeight / static_cast<float>(laneCount), maxLaneHeightPx());
    }

    float graphAxisYFor(float graphTop, float graphH, float rowH, int laneCount) {
        if (laneCount <= 0)
            return graphTop + graphH;

        const float lanesBottom = graphTop + rowH * static_cast<float>(laneCount);
        return juce::jmin(lanesBottom + 16.0f, graphTop + graphH);
    }

    juce::PropertiesFile::Options makeLegacySettingsOptions() {
        juce::PropertiesFile::Options options;
        options.applicationName = "DrumKick";
        options.filenameSuffix = ".settings";
        options.folderName = "DrumKick";
        options.osxLibrarySubFolder = "Application Support";
        options.millisecondsBeforeSaving = 300;
        return options;
    }

    class SettingsStore {
    public:
        SettingsStore() {
            folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                         .getChildFile("DrumKick");
            file = folder.getChildFile("settings.js");
            legacyFile = folder.getChildFile("DrumKick.settings");
            data = new juce::DynamicObject();
            load();
        }

        ~SettingsStore() {
            saveIfNeeded();
        }

        bool containsKey(const juce::String& key) const {
            return data->hasProperty(juce::Identifier(key));
        }

        juce::String getValue(const juce::String& key, const juce::String& fallback = {}) const {
            const auto id = juce::Identifier(key);

            if (! data->hasProperty(id))
                return fallback;

            return data->getProperty(id).toString();
        }

        double getDoubleValue(const juce::String& key, double fallback = 0.0) const {
            const auto id = juce::Identifier(key);

            if (! data->hasProperty(id))
                return fallback;

            const auto value = data->getProperty(id);

            if (value.isDouble() || value.isInt() || value.isInt64() || value.isBool())
                return static_cast<double>(value);

            return value.toString().getDoubleValue();
        }

        int getIntValue(const juce::String& key, int fallback = 0) const {
            const auto id = juce::Identifier(key);

            if (! data->hasProperty(id))
                return fallback;

            const auto value = data->getProperty(id);

            if (value.isDouble() || value.isInt() || value.isInt64() || value.isBool())
                return static_cast<int>(value);

            return value.toString().getIntValue();
        }

        bool getBoolValue(const juce::String& key, bool fallback = false) const {
            const auto id = juce::Identifier(key);

            if (! data->hasProperty(id))
                return fallback;

            const auto value = data->getProperty(id);

            if (value.isBool())
                return static_cast<bool>(value);

            if (value.isDouble() || value.isInt() || value.isInt64())
                return static_cast<double>(value) != 0.0;

            const auto text = value.toString().trim().toLowerCase();
            return text == "1" || text == "true" || text == "yes";
        }

        void setValue(const juce::String& key, const juce::var& value) {
            data->setProperty(juce::Identifier(key), value);
            dirty = true;
        }

        void removeValue(const juce::String& key) {
            const auto id = juce::Identifier(key);

            if (! data->hasProperty(id))
                return;

            data->removeProperty(id);
            dirty = true;
        }

        void saveIfNeeded() {
            if (! dirty)
                return;

            folder.createDirectory();

            if (file.replaceWithText(juce::JSON::toString(juce::var(data.get()), true)))
                dirty = false;
        }

    private:
        void load() {
            if (file.existsAsFile()) {
                const auto parsed = juce::JSON::parse(file.loadFileAsString());

                if (auto* object = parsed.getDynamicObject())
                    data = juce::DynamicObject::Ptr(object);

                return;
            }

            if (legacyFile.existsAsFile())
                migrateLegacy();
        }

        void migrateLegacy() {
            {
                juce::PropertiesFile legacy(makeLegacySettingsOptions());
                const auto& properties = legacy.getAllProperties();

                for (int i = 0; i < properties.size(); ++i) {
                    const auto key = properties.getAllKeys()[i];
                    const auto value = properties.getAllValues()[i];

                    if (key == "bpm" || key == "zoom")
                        setValue(key, value.getDoubleValue());
                    else if (key == "meter")
                        setValue(key, value.getIntValue());
                    else if (key == "bars")
                        setValue(key, value == "1" || value.toLowerCase() == "true");
                    else
                        setValue(key, value);
                }
            }

            saveIfNeeded();
            legacyFile.deleteFile();
        }

        juce::File folder;
        juce::File file;
        juce::File legacyFile;
        juce::DynamicObject::Ptr data;
        bool dirty = false;
    };
}

struct TimelineGridConfig {
    double originMs = 0.0;
    double beatMs = 500.0;
    int beatsPerBar = drumkick::beatsPerBar;
    bool barsMode = true;
};

void drawTimelineGrid(juce::Graphics& g, const juce::Rectangle<float>& geometry, float axisY,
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

class HitGraph : public TimelineGraphComponent
#if ! JUCE_ANDROID
                 , private juce::Timer
#endif
{
public:
    struct Hit {
        int note;
        double timeMs;
    };

    struct Marker {
        int id;
        double timeMs;
        juce::String label;
    };

    HitGraph() {
        liveEndMs = viewEndMs = stoppedEndMs = juce::Time::getMillisecondCounterHiRes();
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
    }

    void setStopped(bool shouldStop) {
        bool changed = false;

        if (shouldStop) {
            if (! stopped.load(std::memory_order_relaxed)) {
                viewEndMs = juce::Time::getMillisecondCounterHiRes();
                stoppedEndMs = viewEndMs;
                stopped.store(true, std::memory_order_relaxed);
                changed = true;
            }
        }
        else {
            if (stopped.exchange(false, std::memory_order_relaxed)) {
                {
                    const juce::SpinLock::ScopedLockType lock(hitLock);
                    hits.clear();
                }

                markers.clear();
                selectedMarkerIds.clear();
                nextMarkerId = 1;
                nextMarkerNumber = 1;
                liveEndMs = viewEndMs = juce::Time::getMillisecondCounterHiRes();
                gridOriginMs = liveEndMs;

                if (onTimeOriginChanged)
                    onTimeOriginChanged(gridOriginMs);

                changed = true;
            }
        }

        if (changed) {
            if (onStoppedChanged)
                onStoppedChanged(shouldStop);

            repaint();
        }
    }

    bool isStopped() const {
        return stopped.load(std::memory_order_relaxed);
    }

    std::function<void(bool)> onStoppedChanged;

    std::vector<drumkick::KitDrum> getKit() const {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        return kit;
    }

    void setKit(const std::vector<drumkick::KitDrum>& newKit) {
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            kit = newKit;
        }

        repaint();
    }

    std::function<void()> onLanesReordered;
    std::function<void(double)> onTimeOriginChanged;

    void setPatternOverlay(const std::vector<drumkick::PatternHit>& newHits) {
        patternOverlayHits = newHits;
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

        if (stopped.load(std::memory_order_relaxed))
            repaint();
    }

    juce::String serializeSession(double bpm, int meter, bool bars) const {
        std::vector<Hit> hitCopy;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            hitCopy = hits;
        }

        const double origin = gridOriginMs;
        juce::DynamicObject::Ptr root = new juce::DynamicObject();
        root->setProperty("format", "DrumKickSession");
        root->setProperty("version", 1);
        root->setProperty("bpm", bpm);
        root->setProperty("meter", meter);
        root->setProperty("barsMode", bars);

        juce::Array<juce::var> notesArray;
        notesArray.ensureStorageAllocated(static_cast<int>(hitCopy.size()));

        for (const auto& hit : hitCopy) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty("note", hit.note);
            obj->setProperty("time", hit.timeMs - origin);
            notesArray.add(juce::var(obj.get()));
        }

        root->setProperty("notes", notesArray);

        juce::Array<juce::var> markersArray;

        for (const auto& marker : markers) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty("time", marker.timeMs - origin);
            obj->setProperty("label", marker.label);
            markersArray.add(juce::var(obj.get()));
        }

        root->setProperty("markers", markersArray);
        return juce::JSON::toString(juce::var(root.get()), true);
    }

    bool loadSession(const juce::String& json, double& bpmOut, int& meterOut, bool& barsOut) {
        const auto parsed = juce::JSON::parse(json);
        auto* root = parsed.getDynamicObject();

        if (root == nullptr || root->getProperty("format").toString() != "DrumKickSession")
            return false;

        const auto bpmVar = root->getProperty("bpm");
        const auto meterVar = root->getProperty("meter");
        const auto barsVar = root->getProperty("barsMode");
        bpmOut = juce::jlimit(40.0, 240.0,
                              bpmVar.isVoid() ? 120.0 : static_cast<double>(bpmVar));
        meterOut = (! meterVar.isVoid() && static_cast<int>(meterVar) == 3) ? 3 : 4;
        barsOut = barsVar.isVoid() ? true : static_cast<bool>(barsVar);

        struct LoadedHit {
            int note;
            double relTimeMs;
        };

        std::vector<LoadedHit> loadedHits;
        double maxRel = 0.0;

        if (auto* notesArray = root->getProperty("notes").getArray()) {
            for (const auto& item : *notesArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const int note = static_cast<int>(obj->getProperty("note"));
                const double rel = static_cast<double>(obj->getProperty("time"));

                if (note >= 0 && note < 128) {
                    loadedHits.push_back({ note, rel });
                    maxRel = juce::jmax(maxRel, rel);
                }
            }
        }

        struct LoadedMarker {
            double relTimeMs;
            juce::String label;
        };

        std::vector<LoadedMarker> loadedMarkers;

        if (auto* markersArray = root->getProperty("markers").getArray()) {
            for (const auto& item : *markersArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const double rel = static_cast<double>(obj->getProperty("time"));
                const auto label = obj->getProperty("label").toString();
                loadedMarkers.push_back({ rel, label.isNotEmpty() ? label : juce::String("M") });
                maxRel = juce::jmax(maxRel, rel);
            }
        }

        const double newOrigin = viewEndMs - maxRel;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            hits.clear();

            for (const auto& loaded : loadedHits)
                hits.push_back({ loaded.note, newOrigin + loaded.relTimeMs });

            std::sort(hits.begin(), hits.end(),
                      [](const Hit& a, const Hit& b) { return a.timeMs < b.timeMs; });
        }

        markers.clear();
        std::sort(loadedMarkers.begin(), loadedMarkers.end(),
                  [](const LoadedMarker& a, const LoadedMarker& b) { return a.relTimeMs < b.relTimeMs; });

        for (const auto& loaded : loadedMarkers)
            markers.push_back({ nextMarkerId++, newOrigin + loaded.relTimeMs, loaded.label });

        selectedMarkerIds.clear();
        nextMarkerNumber = static_cast<int>(markers.size()) + 1;
        gridOriginMs = newOrigin;

        if (onTimeOriginChanged)
            onTimeOriginChanged(newOrigin);

        repaint();
        return true;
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

    bool handleMouseDownCustom(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();

        if (touches.size() == 1) {
            const int row = laneIndexAtY(e.position.y);

            if (e.position.x < getGeometry().getX() && row >= 0) {
                laneDragPointer = id;
                laneDragIndex = row;
                repaint();
                return true;
            }
        }
        else if (touches.size() == 2) {
            laneDragPointer = -1;
            laneDragIndex = -1;
        }

        return false;
    }

    bool handleMouseDragCustom(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();

        if (id == laneDragPointer && touches.size() == 1) {
            const int row = laneIndexAtY(e.position.y);

            if (row >= 0 && row != laneDragIndex) {
                moveLane(laneDragIndex, row);
                laneDragIndex = row;
            }

            repaint();
            return true;
        }

        return false;
    }

    bool handleMouseUpCustom(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();

        if (id != laneDragPointer)
            return false;

        touches.erase(id);
        laneDragPointer = -1;
        laneDragIndex = -1;

        if (onLanesReordered)
            onLanesReordered();

        repaint();
        return true;
    }

    void onPanStarted() override {
        if (! stopped.load(std::memory_order_relaxed))
            setStopped(true);
    }

    double clampVisibleForComponent(double ms) const override {
        return drumkick::clampVisibleMs(ms);
    }

    double constrainViewEnd(double endMs, double visible) const override {
        return drumkick::clampViewEndMs(endMs, visible, stoppedEndMs, gridOriginMs);
    }

    bool isViewFixed() const override {
        return stopped.load(std::memory_order_relaxed);
    }

    double getLiveViewEndMs() const override {
        return liveEndMs;
    }

private:
    void tick(double frameMs) {
        if (stopped.load(std::memory_order_relaxed))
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

    juce::Rectangle<float> getGeometry() const override {
        return graphGeometryFor(getLocalBounds());
    }

    float getRowHeight(int laneCount) const {
        return graphRowHeightFor(getGeometry().getHeight(), laneCount);
    }

    float getAxisY(float graphTop, float graphH, float rowH, int laneCount) const {
        return graphAxisYFor(graphTop, graphH, rowH, laneCount);
    }

    int laneIndexAtY(float y) const {
        int count = 0;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            count = static_cast<int>(drumkick::enabledKit(kit).size());
        }

        if (count <= 0)
            return -1;

        const auto geometry = getGeometry();
        const float rowH = getRowHeight(count);
        const float localY = y - geometry.getY();

        if (localY < 0.0f || localY >= rowH * static_cast<float>(count))
            return -1;

        return juce::jlimit(0, count - 1, static_cast<int>(localY / rowH));
    }

    void moveLane(int from, int to) {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        std::vector<int> enabledIndices;

        for (int i = 0; i < static_cast<int>(kit.size()); ++i)
            if (kit[static_cast<size_t>(i)].enabled)
                enabledIndices.push_back(i);

        if (from < 0 || to < 0 || from >= static_cast<int>(enabledIndices.size())
            || to >= static_cast<int>(enabledIndices.size()) || from == to)
            return;

        drumkick::moveKitDrum(kit, enabledIndices[static_cast<size_t>(from)],
                              enabledIndices[static_cast<size_t>(to)]);
    }

    bool isMarkerSelected(size_t index) const {
        if (index >= markers.size())
            return false;

        const int id = markers[index].id;
        return std::find(selectedMarkerIds.begin(), selectedMarkerIds.end(), id)
               != selectedMarkerIds.end();
    }

    void toggleMarkerSelection(size_t index) {
        if (index >= markers.size())
            return;

        const int id = markers[index].id;
        auto it = std::find(selectedMarkerIds.begin(), selectedMarkerIds.end(), id);

        if (it != selectedMarkerIds.end()) {
            selectedMarkerIds.erase(it);
        }
        else {
            if (selectedMarkerIds.size() >= 2)
                selectedMarkerIds.erase(selectedMarkerIds.begin());

            selectedMarkerIds.push_back(id);
        }

        repaint();
    }

    void pruneMarkerSelection() {
        selectedMarkerIds.erase(
            std::remove_if(selectedMarkerIds.begin(), selectedMarkerIds.end(), [this](int id) {
                return std::none_of(markers.begin(), markers.end(),
                                    [id](const Marker& marker) { return marker.id == id; });
            }),
            selectedMarkerIds.end());
    }

    void addMarker(double timeMs) {
        auto it = std::lower_bound(markers.begin(), markers.end(), timeMs,
                                   [](const Marker& marker, double t) { return marker.timeMs < t; });
        markers.insert(it, { nextMarkerId++, timeMs, "M" + juce::String(nextMarkerNumber++) });
        selectedMarkerIds.clear();
        repaint();
    }

    void deleteBefore(int index) {
        if (index < 0 || index >= static_cast<int>(markers.size()))
            return;

        const double markerTime = markers[static_cast<size_t>(index)].timeMs;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            hits.erase(std::remove_if(hits.begin(), hits.end(),
                                      [markerTime](const Hit& hit) { return hit.timeMs < markerTime; }),
                       hits.end());
        }

        markers.erase(std::remove_if(markers.begin(), markers.end(),
                                     [markerTime](const Marker& marker) { return marker.timeMs < markerTime; }),
                      markers.end());
        selectedMarkerIds.clear();

        double origin = std::numeric_limits<double>::max();
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);

            for (const auto& hit : hits)
                origin = juce::jmin(origin, hit.timeMs);
        }

        for (const auto& marker : markers)
            origin = juce::jmin(origin, marker.timeMs);

        if (origin < std::numeric_limits<double>::max()) {
            gridOriginMs = origin;

            if (onTimeOriginChanged)
                onTimeOriginChanged(origin);
        }

        repaint();
    }

    void deleteAfter(int index) {
        if (index < 0 || index >= static_cast<int>(markers.size()))
            return;

        const double markerTime = markers[static_cast<size_t>(index)].timeMs;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            hits.erase(std::remove_if(hits.begin(), hits.end(),
                                      [markerTime](const Hit& hit) { return hit.timeMs > markerTime; }),
                       hits.end());
        }

        markers.erase(std::remove_if(markers.begin(), markers.end(),
                                     [markerTime](const Marker& marker) { return marker.timeMs > markerTime; }),
                      markers.end());
        selectedMarkerIds.clear();
        repaint();
    }

    void openMarkerDialog(int index) {
        if (index < 0 || index >= static_cast<int>(markers.size()) || markerDialog != nullptr)
            return;

        auto window = std::make_unique<juce::AlertWindow>("Edit marker", "Marker label",
                                                             juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor("label", markers[static_cast<size_t>(index)].label);
        window->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        window->addButton("Delete", 2);
        window->addButton("Delete before", 3);
        window->addButton("Delete after", 4);
        window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        markerDialog = std::move(window);

        juce::Component::SafePointer<HitGraph> safeThis(this);
        markerDialog->enterModalState(true,
                                      juce::ModalCallbackFunction::create([safeThis, index](int result) {
                                          if (safeThis == nullptr)
                                              return;

                                          safeThis->finishMarkerDialog(index, result);
                                      }),
                                      false);
    }

    void finishMarkerDialog(int index, int result) {
        if (markerDialog == nullptr)
            return;

        const auto text = markerDialog->getTextEditorContents("label").trim();
        markerDialog.reset();

        if (index < 0 || index >= static_cast<int>(markers.size())) {
            repaint();
            return;
        }

        if (result == 1 || result == 3 || result == 4)
            markers[static_cast<size_t>(index)].label = text.isNotEmpty() ? text : juce::String("M");

        if (result == 2) {
            markers.erase(markers.begin() + index);
            pruneMarkerSelection();
        }
        else if (result == 3) {
            deleteBefore(index);
        }
        else if (result == 4) {
            deleteAfter(index);
        }

        repaint();
    }

    void handleGraphTap(const juce::Point<float>& pos) override {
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

    juce::SpinLock hitLock;
    std::vector<Hit> hits;
    std::vector<drumkick::KitDrum> kit;
    std::vector<Hit> visibleScratch;
    std::vector<drumkick::KitDrum> lanesScratch;
    std::vector<double> lastHitTimeScratch;
    std::vector<float> lastHitXScratch;

    std::vector<Marker> markers;
    std::vector<juce::Rectangle<float>> markerLabelBounds;
    std::vector<int> selectedMarkerIds;
    int nextMarkerId = 1;
    int nextMarkerNumber = 1;
    std::unique_ptr<juce::AlertWindow> markerDialog;

    std::vector<drumkick::PatternHit> patternOverlayHits;
    double lastPruneMs = 0.0;

    double gridOriginMs = 0.0;
    double beatMs = 500.0;
    int gridBeatsPerBar = drumkick::beatsPerBar;
    bool barsMode = true;

    std::atomic<bool> stopped { true };

    int laneDragPointer = -1;
    int laneDragIndex = -1;

   #if JUCE_ANDROID
    std::unique_ptr<juce::VBlankAttachment> vblank;
   #endif
};

class PatternEditor : public TimelineGraphComponent
{
public:
    explicit PatternEditor(SettingsStore& settingsToUse) : settings(settingsToUse) {
        loadButton.setButtonText("Load");
        loadButton.onClick = [this] { chooseLoadFile(); };
        addAndMakeVisible(loadButton);

        saveButton.setButtonText("Save");
        saveButton.onClick = [this] { chooseSaveFile(); };
        addAndMakeVisible(saveButton);

        clearButton.setButtonText("Clear");
        clearButton.onClick = [this] {
            hits.clear();
            repaint();
        };
        addAndMakeVisible(clearButton);

        doneButton.setButtonText("Done");
        doneButton.onClick = [this] {
            if (onDone)
                onDone();
        };
        addAndMakeVisible(doneButton);
    }

    std::function<void()> onDone;

    void setKit(const std::vector<drumkick::KitDrum>& newKit) {
        kit = newKit;
        repaint();
    }

    void setGrid(double newBeatMs, int newBeatsPerBar) {
        newBeatMs = juce::jmax(1.0, newBeatMs);
        newBeatsPerBar = juce::jmax(1, newBeatsPerBar);

        if (gridBeatMs == newBeatMs && gridBeatsPerBar == newBeatsPerBar)
            return;

        gridBeatMs = newBeatMs;
        gridBeatsPerBar = newBeatsPerBar;

        if (! viewInitialised) {
            viewInitialised = true;
            visibleMs = clampVisibleForComponent(gridBeatMs * gridBeatsPerBar);
            viewEndMs = visibleMs;
        }
        else {
            visibleMs = clampVisibleForComponent(visibleMs);
            viewEndMs = constrainViewEnd(viewEndMs, visibleMs);
        }

        repaint();
    }

    const std::vector<drumkick::PatternHit>& getHits() const {
        return hits;
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff15171c));

        g.setColour(juce::Colour(0xffe6eaf0));
        g.setFont(17.0f);
        g.drawText("Drum Pattern", 14, 10, juce::jmax(0, getWidth() - 400), 34,
                   juce::Justification::centredLeft);

        const auto graphArea = getGraphArea();
        const auto geometry = getGeometry();
        const float graphX = geometry.getX();
        const float graphW = geometry.getWidth();
        const float graphTop = geometry.getY();
        const float graphH = geometry.getHeight();
        const int laneCount = static_cast<int>(kit.size());
        const float rowH = graphRowHeightFor(graphH, laneCount);
        const float axisY = graphAxisYFor(graphTop, graphH, rowH, laneCount);

        g.setColour(juce::Colour(0xff252932));
        g.drawRect(graphX, graphTop, graphW, graphH, 1.0f);

        if (laneCount == 0) {
            g.setColour(juce::Colour(0xff6b7382));
            g.setFont(15.0f);
            g.drawText("No drums in kit", static_cast<int>(graphX), static_cast<int>(graphTop),
                       static_cast<int>(graphW), static_cast<int>(graphH),
                       juce::Justification::centred);
            return;
        }

        drawTimelineGrid(g, geometry, axisY, viewEndMs, visibleMs,
                         { 0.0, gridBeatMs, gridBeatsPerBar, true });

        const float labelFontSize = rowH >= 18.0f ? 12.0f : (rowH >= 12.0f ? 10.0f : 8.0f);
        const int labelX = graphArea.getX() + 4;
        const int labelW = static_cast<int>(graphX) - graphArea.getX() - 12;

        for (int row = 0; row < laneCount; ++row) {
            const float y = graphTop + static_cast<float>(row) * rowH;
            g.setColour(juce::Colour(0xff20242c));
            g.drawHorizontalLine(juce::roundToInt(y + rowH * 0.5f), graphX, graphX + graphW);
            g.setColour(juce::Colour(0xffc3c9d4));
            g.setFont(labelFontSize);
            g.drawText(drumkick::kitDrumName(kit[static_cast<size_t>(row)]),
                       labelX, static_cast<int>(y), labelW,
                       juce::jmax(12, static_cast<int>(rowH)),
                       juce::Justification::centredLeft);
        }

        std::array<int, 128> rowForNote;
        rowForNote.fill(-1);

        for (int row = 0; row < laneCount; ++row)
            rowForNote[static_cast<size_t>(kit[static_cast<size_t>(row)].note)] = row;

        constexpr float crossHalf = 5.0f;

        for (const auto& hit : hits) {
            if (hit.note < 0 || hit.note >= 128)
                continue;

            const int row = rowForNote[static_cast<size_t>(hit.note)];

            if (row < 0 || hit.step < 0)
                continue;

            const double timeMs = drumkick::patternStepToTimeMs(hit.step, 0.0, gridBeatMs);

            if (timeMs < viewEndMs - visibleMs || timeMs > viewEndMs)
                continue;

            const float x = drumkick::timeToX(timeMs, viewEndMs, visibleMs, graphX, graphW);
            const float y = graphTop + static_cast<float>(row) * rowH + rowH * 0.5f;
            g.setColour(noteColour(hit.note));
            g.drawLine(x - crossHalf, y - crossHalf, x + crossHalf, y + crossHalf, 2.0f);
            g.drawLine(x - crossHalf, y + crossHalf, x + crossHalf, y - crossHalf, 2.0f);
        }
    }

    void resized() override {
        auto top = getLocalBounds().reduced(12).removeFromTop(48);
        doneButton.setBounds(top.removeFromRight(84).reduced(0, 8));
        top.removeFromRight(6);
        clearButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        saveButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        loadButton.setBounds(top.removeFromRight(64).reduced(0, 8));
    }

private:
    void handleGraphTap(const juce::Point<float>& pos) override {
        const auto geometry = getGeometry();
        constexpr float startTolerance = 16.0f;

        if (pos.x < geometry.getX() - startTolerance || pos.x > geometry.getRight())
            return;

        const int row = laneIndexAtY(pos.y);

        if (row < 0)
            return;

        const int step = drumkick::patternStepAtTimeMs(xToTimeMs(pos.x), 0.0, gridBeatMs);
        toggleHit(kit[static_cast<size_t>(row)].note, step);
        repaint();
    }

    double clampVisibleForComponent(double ms) const override {
        return drumkick::clampVisibleMs(ms);
    }

    double constrainViewEnd(double endMs, double visible) const override {
        return juce::jmax(visible, endMs);
    }

    bool isViewFixed() const override {
        return true;
    }

    double getLiveViewEndMs() const override {
        return viewEndMs;
    }

    juce::Rectangle<int> getGraphArea() const {
        auto area = getLocalBounds().reduced(12);
        area.removeFromTop(48);
        area.removeFromTop(20);
        area.removeFromTop(4);
        return area;
    }

    juce::Rectangle<float> getGeometry() const override {
        return graphGeometryFor(getGraphArea());
    }

    int laneIndexAtY(float y) const {
        const int count = static_cast<int>(kit.size());

        if (count <= 0)
            return -1;

        const auto geometry = getGeometry();
        const float rowH = graphRowHeightFor(geometry.getHeight(), count);
        const float localY = y - geometry.getY();

        if (localY < 0.0f || localY >= rowH * static_cast<float>(count))
            return -1;

        return juce::jlimit(0, count - 1, static_cast<int>(localY / rowH));
    }

    void toggleHit(int note, int step) {
        const auto it = std::find_if(hits.begin(), hits.end(),
                                     [note, step](const drumkick::PatternHit& hit) {
                                         return hit.note == note && hit.step == step;
                                     });

        if (it != hits.end()) {
            hits.erase(it);
        }
        else {
            hits.push_back({ note, step });
        }
    }

    juce::String serializePattern() const {
        juce::DynamicObject::Ptr root = new juce::DynamicObject();
        root->setProperty("format", "DrumKickPattern");
        root->setProperty("version", 1);

        juce::Array<juce::var> hitsArray;
        hitsArray.ensureStorageAllocated(static_cast<int>(hits.size()));

        for (const auto& hit : hits) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty("note", hit.note);
            obj->setProperty("step", hit.step);
            hitsArray.add(juce::var(obj.get()));
        }

        root->setProperty("hits", hitsArray);
        return juce::JSON::toString(juce::var(root.get()), true);
    }

    bool loadPattern(const juce::String& json) {
        const auto parsed = juce::JSON::parse(json);
        auto* root = parsed.getDynamicObject();

        if (root == nullptr || root->getProperty("format").toString() != "DrumKickPattern")
            return false;

        std::vector<drumkick::PatternHit> loadedHits;

        if (auto* hitsArray = root->getProperty("hits").getArray()) {
            for (const auto& item : *hitsArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const int note = static_cast<int>(obj->getProperty("note"));
                const int step = static_cast<int>(obj->getProperty("step"));

                if (note < 0 || note >= 128 || step < 0)
                    continue;

                const bool duplicate = std::any_of(
                    loadedHits.begin(), loadedHits.end(),
                    [note, step](const drumkick::PatternHit& hit) {
                        return hit.note == note && hit.step == step;
                    });
                if (! duplicate)
                    loadedHits.push_back({ note, step });
            }
        }

        hits = std::move(loadedHits);
        repaint();
        return true;
    }

    bool useNativeFileChooser() const {
       #if JUCE_ANDROID
        return false;
       #else
        return true;
       #endif
    }

    juce::File defaultPatternDirectory() const {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("patterns");
        dir.createDirectory();
        return dir;
    }

    juce::File rememberedDirectory() const {
        const auto saved = settings.getValue("patternDirectory", "");

        if (saved.isNotEmpty()) {
            juce::File dir(saved);

            if (dir.isDirectory())
                return dir;
        }

        return defaultPatternDirectory();
    }

    void rememberDirectoryOf(const juce::File& file) {
        const auto parent = file.getParentDirectory();

        if (parent == juce::File())
            return;

        settings.setValue("patternDirectory", parent.getFullPathName());
        settings.saveIfNeeded();
    }

    void chooseSaveFile() {
        const auto dir = rememberedDirectory();
        const auto name = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".drumpat";
        fileChooser = std::make_unique<juce::FileChooser>("Save pattern", dir.getChildFile(name),
                                                          "*.drumpat", useNativeFileChooser(),
                                                          false, this);
        juce::Component::SafePointer<PatternEditor> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode
                                     | juce::FileBrowserComponent::canSelectFiles
                                     | juce::FileBrowserComponent::warnAboutOverwriting,
                                 [safeThis](const juce::FileChooser& chooser) {
                                     if (safeThis == nullptr)
                                         return;

                                     auto file = chooser.getResult();

                                     if (file == juce::File())
                                         return;

                                     if (file.getFileExtension().isEmpty())
                                         file = file.withFileExtension(".drumpat");

                                     safeThis->rememberDirectoryOf(file);

                                     if (! file.replaceWithText(safeThis->serializePattern())) {
                                         juce::AlertWindow::showMessageBoxAsync(
                                             juce::MessageBoxIconType::WarningIcon, "Save failed",
                                             "Could not write " + file.getFileName(), "OK",
                                             safeThis.getComponent());
                                     }
                                 });
    }

    void chooseLoadFile() {
        const auto dir = rememberedDirectory();
        fileChooser = std::make_unique<juce::FileChooser>("Load pattern", dir, "*.drumpat",
                                                          useNativeFileChooser(), false, this);
        juce::Component::SafePointer<PatternEditor> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                     | juce::FileBrowserComponent::canSelectFiles,
                                 [safeThis](const juce::FileChooser& chooser) {
                                     if (safeThis == nullptr)
                                         return;

                                     const auto file = chooser.getResult();

                                     if (! file.existsAsFile())
                                         return;

                                     safeThis->rememberDirectoryOf(file);

                                     if (! safeThis->loadPattern(file.loadFileAsString())) {
                                         juce::AlertWindow::showMessageBoxAsync(
                                             juce::MessageBoxIconType::WarningIcon, "Load failed",
                                             "Could not read " + file.getFileName(), "OK",
                                             safeThis.getComponent());
                                     }
                                 });
    }

    SettingsStore& settings;
    std::vector<drumkick::KitDrum> kit;
    std::vector<drumkick::PatternHit> hits;
    double gridBeatMs = 500.0;
    int gridBeatsPerBar = drumkick::beatsPerBar;
    bool viewInitialised = false;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::TextButton loadButton;
    juce::TextButton saveButton;
    juce::TextButton clearButton;
    juce::TextButton doneButton;
};

class KitEditor : public juce::Component {
public:
    explicit KitEditor(SettingsStore& settingsToUse)
        : settings(settingsToUse), list(*this) {
        setWantsKeyboardFocus(true);

        doneButton.setButtonText("Done");
        doneButton.onClick = [this] {
            if (onDone)
                onDone();
        };
        addAndMakeVisible(doneButton);

        saveButton.setButtonText("Save");
        saveButton.onClick = [this] { chooseSaveFile(); };
        addAndMakeVisible(saveButton);

        loadButton.setButtonText("Load");
        loadButton.onClick = [this] { chooseLoadFile(); };
        addAndMakeVisible(loadButton);

        addButton.setButtonText("+");
        addButton.onClick = [this] { showAddMenu(); };
        addAndMakeVisible(addButton);

        statusLabel.setFont(juce::FontOptions(12.0f));
        statusLabel.setColour(juce::Label::textColourId, juce::Colour(0xff9aa3b2));
        statusLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(statusLabel);

        viewport.setViewedComponent(&list, false);
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
        viewport.setScrollBarThickness(12);
        addAndMakeVisible(viewport);

        setStatus("Drag the handle to reorder. Use Learn, then hit a pad.");
    }

    ~KitEditor() override {
        viewport.setViewedComponent(nullptr, false);
    }

    std::function<void(const std::vector<drumkick::KitDrum>&)> onKitChanged;
    std::function<void()> onDone;

    void setKit(const std::vector<drumkick::KitDrum>& newKit) {
        kit = newKit;
        cancelLearning();
        list.cancelNoteEdit();
        updateListSize();
        list.repaint();
    }

    bool isLearning() const {
        return learningActive.load(std::memory_order_relaxed);
    }

    void cancelLearning() {
        learnIndex = -1;
        learningActive.store(false, std::memory_order_relaxed);
        list.repaint();
    }

    bool handleMidiNote(int note) {
        if (learnIndex < 0 || learnIndex >= static_cast<int>(kit.size()))
            return false;

        if (note < 0 || note >= 128)
            return true;

        if (drumkick::kitHasNote(kit, note, learnIndex)) {
            setStatus("Note " + juce::String(note) + " is already assigned to another drum. Hit another pad.");
            return true;
        }

        auto next = kit;
        next[static_cast<size_t>(learnIndex)].note = note;
        const auto name = drumkick::kitDrumName(next[static_cast<size_t>(learnIndex)]);
        learnIndex = -1;
        learningActive.store(false, std::memory_order_relaxed);
        commit(std::move(next));
        setStatus(juce::String(name) + " learned note " + juce::String(note) + ".");
        return true;
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff15171c));
        g.setColour(juce::Colour(0xffe6eaf0));
        g.setFont(17.0f);
        g.drawText("Drum Kit", titleArea, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff30363d));
        g.drawHorizontalLine(47, 0.0f, static_cast<float>(getWidth()));
    }

    void resized() override {
        auto area = getLocalBounds();
        auto top = area.removeFromTop(48).reduced(12, 0);

        doneButton.setBounds(top.removeFromRight(76).reduced(0, 8));
        top.removeFromRight(6);
        saveButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        loadButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        addButton.setBounds(top.removeFromRight(44).reduced(0, 8));
        titleArea = top.reduced(4, 0);

        statusLabel.setBounds(area.removeFromTop(24).reduced(16, 0));
        area.removeFromTop(4);
        viewport.setBounds(area.reduced(12, 0).withTrimmedBottom(8));
        updateListSize();
    }

private:
    static constexpr int rowHeight = 40;

    struct KitList : public juce::Component {
        explicit KitList(KitEditor& ownerToUse) : owner(ownerToUse) {
            noteEditor.setFont(juce::FontOptions(13.0f));
            noteEditor.setJustification(juce::Justification::centred);
            noteEditor.setInputRestrictions(3, "0123456789");
            noteEditor.setIndents(2, 0);
            noteEditor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff181c23));
            noteEditor.setColour(juce::TextEditor::textColourId, juce::Colour(0xffffffff));
            noteEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff4b5362));
            noteEditor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff6fb6ff));
            noteEditor.setColour(juce::TextEditor::highlightColourId, juce::Colour(0xff2e4a6b));
            noteEditor.onReturnKey = [this] { commitNoteEdit(); };
            noteEditor.onEscapeKey = [this] { cancelNoteEdit(); };
            noteEditor.onFocusLost = [this] { commitNoteEdit(); };
            addChildComponent(noteEditor);
        }

        void resized() override {
            if (editingRow >= 0)
                positionNoteEditor();
        }

        void cancelNoteEdit() {
            if (editingRow < 0)
                return;

            editingRow = -1;
            noteEditor.giveAwayKeyboardFocus();
            noteEditor.setVisible(false);
            owner.grabKeyboardFocus();

            if (auto* peer = owner.getPeer())
                peer->refreshTextInputTarget();

            repaint();
        }

        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colour(0xff15171c));

            if (owner.kit.empty()) {
                g.setColour(juce::Colour(0xff6b7382));
                g.setFont(15.0f);
                g.drawText("No drums in kit. Press + to add one.",
                           8, 12, juce::jmax(0, getWidth() - 16), 36,
                           juce::Justification::centred);
                return;
            }

            for (int row = 0; row < static_cast<int>(owner.kit.size()); ++row) {
                juce::Rectangle<int> tick, handle, name, note, learn, del;
                layoutRow(row, tick, handle, name, note, learn, del);

                const bool enabled = owner.kit[static_cast<size_t>(row)].enabled;
                const bool learning = row == owner.learnIndex;
                const bool dragging = row == draggingIndex;
                const auto rowArea = rowBounds(row).reduced(6, 2).toFloat();
                auto background = learning ? juce::Colour(0xff24384f) : juce::Colour(0xff20242c);

                if (! enabled)
                    background = background.darker(0.25f);

                if (dragging)
                    background = background.brighter(0.12f);

                g.setColour(background);
                g.fillRoundedRectangle(rowArea, 6.0f);
                g.setColour(learning ? juce::Colour(0xff6fb6ff)
                                     : (dragging ? juce::Colour(0xff8b93a3) : juce::Colour(0xff30363d)));
                g.drawRoundedRectangle(rowArea, 6.0f, 1.0f);

                auto tickBox = tick.withSizeKeepingCentre(18, 18).toFloat();
                g.setColour(enabled ? juce::Colour(0xff2e4a6b) : juce::Colour(0xff252a33));
                g.fillRoundedRectangle(tickBox, 4.0f);
                g.setColour(enabled ? juce::Colour(0xff6fb6ff) : juce::Colour(0xff4b5362));
                g.drawRoundedRectangle(tickBox, 4.0f, 1.2f);

                if (enabled) {
                    juce::Path check;
                    check.startNewSubPath(tickBox.getX() + 3.6f, tickBox.getCentreY());
                    check.lineTo(tickBox.getX() + 7.4f, tickBox.getBottom() - 4.4f);
                    check.lineTo(tickBox.getRight() - 3.2f, tickBox.getY() + 4.2f);
                    g.setColour(juce::Colour(0xffffffff));
                    g.strokePath(check, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                                             juce::PathStrokeType::rounded));
                }

                const float cx = static_cast<float>(handle.getCentreX());
                const float cy = static_cast<float>(handle.getCentreY());
                g.setColour(enabled ? juce::Colour(0xff8b93a3) : juce::Colour(0xff555d6b));

                for (const int dy : { -5, 0, 5 })
                    g.drawLine(cx - 5.0f, cy + static_cast<float>(dy),
                               cx + 5.0f, cy + static_cast<float>(dy), 1.5f);

                g.setColour(enabled ? juce::Colour(0xffe6eaf0) : juce::Colour(0xff6f7785));
                g.setFont(14.0f);
                g.drawText(drumkick::kitDrumName(owner.kit[static_cast<size_t>(row)]),
                           name, juce::Justification::centredLeft, true);

                const auto noteArea = note.toFloat();
                g.setColour(juce::Colour(0xff181c23));
                g.fillRoundedRectangle(noteArea, 4.0f);
                g.setColour(juce::Colour(0xff353c4a));
                g.drawRoundedRectangle(noteArea, 4.0f, 1.0f);
                g.setColour(enabled ? juce::Colour(0xffb8c0cc) : juce::Colour(0xff626a78));
                g.setFont(12.0f);
                g.drawText("Note " + juce::String(owner.kit[static_cast<size_t>(row)].note),
                           note, juce::Justification::centred, false);

                const auto learnArea = learn.toFloat();
                g.setColour(learning ? juce::Colour(0xff2e4a6b) : juce::Colour(0xff2b303a));
                g.fillRoundedRectangle(learnArea, 5.0f);
                g.setColour(learning ? juce::Colour(0xff6fb6ff) : juce::Colour(0xff454d5c));
                g.drawRoundedRectangle(learnArea, 5.0f, 1.0f);
                g.setColour(learning ? juce::Colour(0xffffffff)
                                     : (enabled ? juce::Colour(0xffd4dae4) : juce::Colour(0xff7a8290)));
                g.setFont(12.0f);
                g.drawText(learning ? "Press pad..." : "Learn", learn,
                           juce::Justification::centred, false);

                const auto deleteArea = del.toFloat();
                g.setColour(juce::Colour(0xff34272b));
                g.fillRoundedRectangle(deleteArea, 5.0f);
                g.setColour(juce::Colour(0xff5d3a42));
                g.drawRoundedRectangle(deleteArea, 5.0f, 1.0f);
                g.setColour(enabled ? juce::Colour(0xffffb3b3) : juce::Colour(0xff9c747c));
                g.setFont(15.0f);
                g.drawText(juce::String::fromUTF8("\xc3\x97"), del,
                           juce::Justification::centred, false);
            }
        }

        void mouseDown(const juce::MouseEvent& e) override {
            commitNoteEdit();
            setViewportIgnoreDragFlag(false);
            draggingIndex = -1;
            dragStartIndex = -1;

            const int row = rowAt(e.position.y);

            if (row < 0 || row >= static_cast<int>(owner.kit.size()))
                return;

            juce::Rectangle<int> tick, handle, name, note, learn, del;
            layoutRow(row, tick, handle, name, note, learn, del);
            const auto point = e.position.toInt();

            if (tick.contains(point)) {
                owner.toggleEnabled(row);
                return;
            }

            if (note.contains(point)) {
                owner.cancelLearning();
                beginNoteEdit(row, note);
                return;
            }

            if (learn.contains(point)) {
                owner.toggleLearn(row);
                return;
            }

            if (del.contains(point)) {
                owner.deleteDrum(row);
                return;
            }

            if (handle.contains(point)) {
                owner.cancelLearning();
                draggingIndex = row;
                dragStartIndex = row;
                setViewportIgnoreDragFlag(true);
                repaint();
            }
        }

        void mouseDrag(const juce::MouseEvent& e) override {
            if (draggingIndex < 0 || owner.kit.empty())
                return;

            const int target = rowAtClamped(e.position.y);

            if (target >= 0 && target != draggingIndex) {
                drumkick::moveKitDrum(owner.kit, draggingIndex, target);
                draggingIndex = target;
                repaint();
            }
        }

        void mouseUp(const juce::MouseEvent& e) override {
            juce::ignoreUnused(e);

            if (draggingIndex < 0)
                return;

            const bool reordered = draggingIndex != dragStartIndex;
            draggingIndex = -1;
            dragStartIndex = -1;
            setViewportIgnoreDragFlag(false);

            if (reordered)
                owner.commitCurrentKit();
            else
                repaint();
        }

    private:
        void beginNoteEdit(int row, const juce::Rectangle<int>& noteArea) {
            editingRow = row;
            noteEditor.setText(juce::String(owner.kit[static_cast<size_t>(row)].note), false);
            noteEditor.setBounds(noteArea);
            noteEditor.setVisible(true);
            noteEditor.toFront(false);
            noteEditor.grabKeyboardFocus();
            noteEditor.selectAll();
            owner.setStatus("Enter a MIDI note (0-127) and press Enter.");
            repaint();
        }

        void positionNoteEditor() {
            if (editingRow < 0 || editingRow >= static_cast<int>(owner.kit.size()))
                return;

            juce::Rectangle<int> tick, handle, name, note, learn, del;
            layoutRow(editingRow, tick, handle, name, note, learn, del);
            noteEditor.setBounds(note);
        }

        void commitNoteEdit() {
            if (editingRow < 0)
                return;

            const int row = editingRow;
            const auto text = noteEditor.getText().trim();
            editingRow = -1;
            noteEditor.giveAwayKeyboardFocus();
            noteEditor.setVisible(false);
            owner.grabKeyboardFocus();

            if (auto* peer = owner.getPeer())
                peer->refreshTextInputTarget();

            if (row < 0 || row >= static_cast<int>(owner.kit.size())) {
                repaint();
                return;
            }

            if (text.isEmpty() || ! text.containsOnly("0123456789")) {
                owner.setStatus("Note must be a number from 0 to 127.");
                repaint();
                return;
            }

            const int note = text.getIntValue();

            if (note < 0 || note > 127) {
                owner.setStatus("Note must be a number from 0 to 127.");
                repaint();
                return;
            }

            if (drumkick::kitHasNote(owner.kit, note, row)) {
                owner.setStatus("Note " + juce::String(note) + " is already assigned to another drum.");
                repaint();
                return;
            }

            const auto currentName = juce::String(
                drumkick::kitDrumName(owner.kit[static_cast<size_t>(row)]));

            if (owner.kit[static_cast<size_t>(row)].note == note) {
                owner.setStatus(currentName + " note remains " + juce::String(note) + ".");
                repaint();
                return;
            }

            auto next = owner.kit;
            next[static_cast<size_t>(row)].note = note;
            const auto name = juce::String(drumkick::kitDrumName(next[static_cast<size_t>(row)]));
            owner.commit(std::move(next));
            owner.setStatus(name + " note set to " + juce::String(note) + ".");
        }

        juce::Rectangle<int> rowBounds(int row) const {
            return { 0, 4 + row * rowHeight, getWidth(), rowHeight };
        }

        int rowAt(float y) const {
            const int row = static_cast<int>(std::floor((y - 4.0f) / static_cast<float>(rowHeight)));

            if (row < 0 || row >= static_cast<int>(owner.kit.size()))
                return -1;

            return row;
        }

        int rowAtClamped(float y) const {
            if (owner.kit.empty())
                return -1;

            const int row = static_cast<int>(std::floor((y - 4.0f) / static_cast<float>(rowHeight)));
            return juce::jlimit(0, static_cast<int>(owner.kit.size()) - 1, row);
        }

        void layoutRow(int row, juce::Rectangle<int>& tick, juce::Rectangle<int>& handle,
                       juce::Rectangle<int>& name, juce::Rectangle<int>& note,
                       juce::Rectangle<int>& learn, juce::Rectangle<int>& del) const {
            auto inner = rowBounds(row).reduced(10, 3);
            tick = inner.removeFromLeft(28);
            handle = inner.removeFromLeft(24);
            inner.removeFromLeft(4);
            del = inner.removeFromRight(34).reduced(0, 4);
            inner.removeFromRight(6);
            learn = inner.removeFromRight(88).reduced(0, 4);
            inner.removeFromRight(10);
            note = inner.removeFromRight(78);
            inner.removeFromRight(6);
            name = inner;
        }

        KitEditor& owner;
        juce::TextEditor noteEditor;
        int editingRow = -1;
        int draggingIndex = -1;
        int dragStartIndex = -1;
    };

    void updateListSize() {
        if (viewport.getWidth() <= 0)
            return;

        const int contentHeight = 8 + static_cast<int>(kit.size()) * rowHeight;
        const int height = juce::jmax(viewport.getHeight(), contentHeight);
        const int scrollWidth = contentHeight > viewport.getHeight() ? viewport.getScrollBarThickness() : 0;
        list.setSize(juce::jmax(100, viewport.getWidth() - scrollWidth), height);
    }

    void setStatus(const juce::String& text) {
        statusLabel.setText(text, juce::dontSendNotification);
    }

    void commit(std::vector<drumkick::KitDrum> next) {
        cancelLearning();
        kit = std::move(next);
        updateListSize();
        list.repaint();

        if (onKitChanged)
            onKitChanged(kit);
    }

    void commitCurrentKit() {
        commit(kit);
    }

    void toggleEnabled(int row) {
        if (row < 0 || row >= static_cast<int>(kit.size()))
            return;

        auto next = kit;
        next[static_cast<size_t>(row)].enabled = ! next[static_cast<size_t>(row)].enabled;
        const bool enabled = next[static_cast<size_t>(row)].enabled;
        const auto name = drumkick::kitDrumName(next[static_cast<size_t>(row)]);
        commit(std::move(next));
        setStatus((enabled ? "Enabled " : "Disabled ") + juce::String(name) + ".");
    }

    void toggleLearn(int row) {
        if (row < 0 || row >= static_cast<int>(kit.size()))
            return;

        if (learnIndex == row) {
            cancelLearning();
            setStatus("Learn cancelled.");
            return;
        }

        cancelLearning();
        learnIndex = row;
        learningActive.store(true, std::memory_order_relaxed);
        setStatus("Learning " + juce::String(drumkick::kitDrumName(kit[static_cast<size_t>(row)]))
                  + ": hit a pad...");
        list.repaint();
    }

    void deleteDrum(int row) {
        if (row < 0 || row >= static_cast<int>(kit.size()))
            return;

        const auto name = drumkick::kitDrumName(kit[static_cast<size_t>(row)]);
        auto next = kit;
        next.erase(next.begin() + row);
        commit(std::move(next));
        setStatus("Removed " + juce::String(name) + ".");
    }

    void showAddMenu() {
        juce::PopupMenu menu;
        std::vector<int> catalogIndexById(1, -1);
        juce::String currentCategory;
        bool anyItem = false;
        int menuId = 1;
        const auto& catalog = drumkick::drumCatalog();

        for (int i = 0; i < static_cast<int>(catalog.size()); ++i) {
            const auto& definition = catalog[static_cast<size_t>(i)];

            if (drumkick::kitHasId(kit, definition.id))
                continue;

            if (currentCategory != definition.category) {
                currentCategory = definition.category;
                menu.addSectionHeader(currentCategory);
            }

            const bool noteInUse = drumkick::kitHasNote(kit, definition.defaultNote);
            auto text = juce::String(definition.name) + "  (note "
                        + juce::String(definition.defaultNote);

            if (noteInUse)
                text += ", in use";

            text += ")";
            menu.addItem(menuId, text, ! noteInUse, false);
            catalogIndexById.push_back(noteInUse ? -1 : i);
            ++menuId;
            anyItem = true;
        }

        if (! anyItem) {
            menu.addItem(menuId, "All common drums are already in the kit", false, false);
            catalogIndexById.push_back(-1);
        }

        juce::Component::SafePointer<KitEditor> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addButton),
                           [safeThis, catalogIndexById](int result) {
                               if (safeThis == nullptr || result <= 0
                                   || result >= static_cast<int>(catalogIndexById.size()))
                                   return;

                               const int catalogIndex = catalogIndexById[static_cast<size_t>(result)];

                               if (catalogIndex >= 0)
                                   safeThis->addDrum(catalogIndex);
                           });
    }

    void addDrum(int catalogIndex) {
        const auto& catalog = drumkick::drumCatalog();

        if (catalogIndex < 0 || catalogIndex >= static_cast<int>(catalog.size()))
            return;

        const auto& definition = catalog[static_cast<size_t>(catalogIndex)];

        if (drumkick::kitHasId(kit, definition.id)
            || drumkick::kitHasNote(kit, definition.defaultNote))
            return;

        auto next = kit;
        next.push_back({ definition.id, definition.defaultNote });
        const auto name = juce::String(definition.name);
        const int note = definition.defaultNote;
        commit(std::move(next));
        setStatus("Added " + name + " (note " + juce::String(note) + ").");
    }

    bool useNativeFileChooser() const {
       #if JUCE_ANDROID
        return false;
       #else
        return true;
       #endif
    }

    juce::File defaultKitDirectory() const {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("kits");
        dir.createDirectory();
        return dir;
    }

    juce::File rememberedDirectory() const {
        const auto saved = settings.getValue("kitDirectory", "");

        if (saved.isNotEmpty()) {
            juce::File dir(saved);

            if (dir.isDirectory())
                return dir;
        }

        return defaultKitDirectory();
    }

    void rememberDirectoryOf(const juce::File& file) {
        const auto parent = file.getParentDirectory();

        if (parent == juce::File())
            return;

        settings.setValue("kitDirectory", parent.getFullPathName());
        settings.saveIfNeeded();
    }

    juce::String serializeKitFile() const {
        juce::DynamicObject::Ptr root = new juce::DynamicObject();
        root->setProperty("format", "DrumKickKit");
        root->setProperty("version", 1);

        juce::Array<juce::var> drumsArray;
        drumsArray.ensureStorageAllocated(static_cast<int>(kit.size()));

        for (const auto& drum : kit) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty("id", juce::String(drum.id));
            obj->setProperty("name", juce::String(drumkick::kitDrumName(drum)));
            obj->setProperty("note", drum.note);
            obj->setProperty("enabled", drum.enabled);
            drumsArray.add(juce::var(obj.get()));
        }

        root->setProperty("drums", drumsArray);
        return juce::JSON::toString(juce::var(root.get()), true);
    }

    bool loadKitFile(const juce::String& json) {
        const auto parsed = juce::JSON::parse(json);
        auto* root = parsed.getDynamicObject();

        if (root == nullptr || root->getProperty("format").toString() != "DrumKickKit")
            return false;

        auto* drumsArray = root->getProperty("drums").getArray();

        if (drumsArray == nullptr)
            return false;

        std::vector<drumkick::KitDrum> loaded;

        for (const auto& item : *drumsArray) {
            auto* obj = item.getDynamicObject();

            if (obj == nullptr)
                continue;

            const auto id = obj->getProperty("id").toString();
            const auto name = obj->getProperty("name").toString();
            const auto enabledValue = obj->getProperty("enabled");
            const auto noteValue = obj->getProperty("note");

            if (! (noteValue.isInt() || noteValue.isDouble()))
                continue;

            const int note = static_cast<int>(noteValue);

            if (note < 0 || note >= 128)
                continue;

            const drumkick::DrumDefinition* definition = drumkick::findCatalogDrum(id.toStdString());

            if (definition == nullptr && name.isNotEmpty())
                definition = drumkick::findCatalogDrumByName(name.toStdString());

            std::string drumId;

            if (definition != nullptr)
                drumId = definition->id;
            else if (id.isNotEmpty())
                drumId = id.toStdString();
            else
                continue;

            if (drumkick::kitHasId(loaded, drumId) || drumkick::kitHasNote(loaded, note))
                continue;

            const bool enabled = enabledValue.isVoid() ? true : static_cast<bool>(enabledValue);
            loaded.push_back({ drumId, note, enabled });
        }

        commit(drumkick::sanitizeKit(loaded));
        return true;
    }

    void chooseSaveFile() {
        const auto dir = rememberedDirectory();
        const auto name = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".drumkit";
        fileChooser = std::make_unique<juce::FileChooser>("Save drum kit", dir.getChildFile(name),
                                                          "*.drumkit", useNativeFileChooser(),
                                                          false, this);
        juce::Component::SafePointer<KitEditor> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode
                                     | juce::FileBrowserComponent::canSelectFiles
                                     | juce::FileBrowserComponent::warnAboutOverwriting,
                                 [safeThis](const juce::FileChooser& chooser) {
                                     if (safeThis == nullptr)
                                         return;

                                     auto file = chooser.getResult();

                                     if (file == juce::File())
                                         return;

                                     if (file.getFileExtension().isEmpty())
                                         file = file.withFileExtension(".drumkit");

                                     safeThis->rememberDirectoryOf(file);

                                     if (! file.replaceWithText(safeThis->serializeKitFile())) {
                                         juce::AlertWindow::showMessageBoxAsync(
                                             juce::MessageBoxIconType::WarningIcon, "Save failed",
                                             "Could not write " + file.getFileName(), "OK",
                                             safeThis.getComponent());
                                         return;
                                     }

                                     safeThis->setStatus("Saved " + file.getFileName() + ".");
                                 });
    }

    void chooseLoadFile() {
        const auto dir = rememberedDirectory();
        fileChooser = std::make_unique<juce::FileChooser>("Load drum kit", dir, "*.drumkit",
                                                          useNativeFileChooser(), false, this);
        juce::Component::SafePointer<KitEditor> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                     | juce::FileBrowserComponent::canSelectFiles,
                                 [safeThis](const juce::FileChooser& chooser) {
                                     if (safeThis == nullptr)
                                         return;

                                     const auto file = chooser.getResult();

                                     if (! file.existsAsFile())
                                         return;

                                     safeThis->rememberDirectoryOf(file);

                                     if (! safeThis->loadKitFile(file.loadFileAsString())) {
                                         juce::AlertWindow::showMessageBoxAsync(
                                             juce::MessageBoxIconType::WarningIcon, "Load failed",
                                             "Could not read " + file.getFileName(), "OK",
                                             safeThis.getComponent());
                                         return;
                                     }

                                     safeThis->setStatus("Loaded " + file.getFileName() + ".");
                                 });
    }

    SettingsStore& settings;
    std::vector<drumkick::KitDrum> kit;
    int learnIndex = -1;
    std::atomic<bool> learningActive { false };
    KitList list;
    juce::Viewport viewport;
    juce::TextButton addButton;
    juce::TextButton loadButton;
    juce::TextButton saveButton;
    juce::TextButton doneButton;
    juce::Label statusLabel;
    juce::Rectangle<int> titleArea;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

namespace {
    drumkick::MidiHitQueue midiHitQueue;
}

#if JUCE_ANDROID
namespace {
    juce::SpinLock androidMidiLock;
    juce::String androidMidiStatus { "No MIDI input - connect drumkit" };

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
        midiHitQueue.push(static_cast<int>(note), hitMs);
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
        gridOriginMs = juce::Time::getMillisecondCounterHiRes();

        const double savedBpm = juce::jlimit(40.0, 240.0, settings.getDoubleValue("bpm", 120.0));
        const int savedMeter = settings.getIntValue("meter", drumkick::beatsPerBar) == 3 ? 3 : drumkick::beatsPerBar;
        barsMode = settings.getBoolValue("bars", true);
        const double savedZoom = drumkick::clampVisibleMs(settings.getDoubleValue("zoom", drumkick::defaultVisibleMs));
        lastSavedZoom = savedZoom;

        if (settings.containsKey("kit")) {
            std::vector<drumkick::KitDrum> loadedKit;

            if (drumkick::parseKit(settings.getValue("kit", "").toStdString(), loadedKit))
                kit = drumkick::sanitizeKit(loadedKit);
            else
                kit = drumkick::defaultKit();
        }
        else {
            const auto legacyLanes = drumkick::parseLanes(settings.getValue("lanes", "").toStdString());
            kit = legacyLanes.empty() ? drumkick::defaultKit() : drumkick::kitFromLanes(legacyLanes);
            settings.removeValue("lanes");
        }

        const auto kitText = juce::String(drumkick::serializeKit(kit));

        if (settings.getValue("kit", "") != kitText) {
            settings.setValue("kit", kitText);
            settings.saveIfNeeded();
        }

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
            settings.setValue("bpm", bpmSlider.getValue());
            updateGraphGrid();
            if (graph.isStopped())
                graph.repaint();
        };
        bpmSlider.onDragEnd = [this] {
            settings.saveIfNeeded();
        };
        bpmSlider.setColour(juce::Slider::backgroundColourId, juce::Colour(0xff3c4454));
        bpmSlider.setColour(juce::Slider::trackColourId, juce::Colour(0xff4db8ff));
        bpmSlider.setColour(juce::Slider::thumbColourId, juce::Colour(0xff4db8ff));
        addAndMakeVisible(bpmSlider);

        metroButton.onClick = [this] { toggleMetronome(); };
        addAndMakeVisible(metroButton);

        startButton.setButtonText("Start");
        startButton.onClick = [this] {
            graph.setStopped(! graph.isStopped());
        };
        addAndMakeVisible(startButton);

        graph.onStoppedChanged = [this](bool stoppedNow) { handleStoppedChanged(stoppedNow); };

        metro.beatsPerBar.store(savedMeter, std::memory_order_relaxed);
        meterButton.setButtonText(savedMeter == 4 ? "4/4" : "3/4");
        meterButton.onClick = [this] {
            const int newMeter = metro.beatsPerBar.load(std::memory_order_relaxed) == 4 ? 3 : 4;
            metro.beatsPerBar.store(newMeter, std::memory_order_relaxed);
            meterButton.setButtonText(newMeter == 4 ? "4/4" : "3/4");
            settings.setValue("meter", newMeter);
            settings.saveIfNeeded();
            repaint(beatArea);
            updateGraphGrid();
            if (graph.isStopped())
                graph.repaint();
        };

        axisButton.setButtonText(barsMode ? "Bars" : "Secs");
        axisButton.onClick = [this] {
            barsMode = ! barsMode;
            axisButton.setButtonText(barsMode ? "Bars" : "Secs");
            settings.setValue("bars", barsMode);
            settings.saveIfNeeded();
            updateGraphGrid();
            graph.repaint();
        };

        resetButton.setButtonText("Reset");
        resetButton.onClick = [this] { resetSettings(); };

        hamburgerButton.onClick = [this] {
            if (patternEditor.isVisible() || kitEditor.isVisible())
                return;

            optionsDialog.open(*this);
        };
        addAndMakeVisible(hamburgerButton);
        addChildComponent(optionsDialog);

        saveButton.setButtonText("Save");
        saveButton.onClick = [this] { saveSession(); };
        addAndMakeVisible(saveButton);

        loadButton.setButtonText("Load");
        loadButton.onClick = [this] { showLoadMenu(); };
        addAndMakeVisible(loadButton);

        patternButton.setButtonText("Pattern");
        patternButton.onClick = [this] { showPatternEditor(true); };
        addAndMakeVisible(patternButton);

        kitButton.setButtonText("Kit");
        kitButton.onClick = [this] { showKitEditor(true); };
        addAndMakeVisible(kitButton);

        patternEditor.onDone = [this] { showPatternEditor(false); };
        addChildComponent(patternEditor);

        kitEditor.onDone = [this] { showKitEditor(false); };
        kitEditor.onKitChanged = [this](const std::vector<drumkick::KitDrum>& newKit) {
            applyKit(newKit);
        };
        addChildComponent(kitEditor);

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
        graph.setKit(kit);
        patternEditor.setKit(drumkick::enabledKit(kit));
        kitEditor.setKit(kit);
        graph.onLanesReordered = [this] {
            applyKit(graph.getKit());
        };

        graph.onTimeOriginChanged = [this](double newOrigin) {
            gridOriginMs = newOrigin;
            updateGraphGrid();

            if (graph.isStopped())
                graph.repaint();
        };

        versionLabel.setText("v" JUCE_APPLICATION_VERSION_STRING, juce::dontSendNotification);
        versionLabel.setFont(juce::FontOptions(11.0f));
        versionLabel.setColour(juce::Label::textColourId, juce::Colour(0xff6b7382));
        versionLabel.setJustificationType(juce::Justification::centredRight);
        versionLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(versionLabel);

       #if JUCE_ANDROID
        statusLabel.setText(getAndroidMidiStatus(), juce::dontSendNotification);
       #else
        refreshMidiInputs();
       #endif

        setSize(1100, 620);
        setAudioChannels(0, 2);
        startTimerHz(60);
    }

    ~MainComponent() override {
        stopTimer();
        settings.saveIfNeeded();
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
        hamburgerButton.setBounds(top.removeFromRight(44).reduced(0, 8));
        top.removeFromRight(6);
        const int sliderWidth = juce::jlimit(90, 340, top.getWidth() - 596);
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
        startButton.setBounds(top.removeFromLeft(76).reduced(0, 8));
        top.removeFromLeft(6);
        patternButton.setBounds(top.removeFromLeft(70).reduced(0, 8));
        top.removeFromLeft(6);
        kitButton.setBounds(top.removeFromLeft(54).reduced(0, 8));
        top.removeFromLeft(6);
        versionLabel.setBounds(top.removeFromLeft(42));
        top.removeFromLeft(6);
        saveButton.setBounds(top.removeFromLeft(54).reduced(0, 8));
        top.removeFromLeft(6);
        loadButton.setBounds(top.removeFromLeft(54).reduced(0, 8));

        auto info = area.removeFromTop(20);
        const int timingWidth = juce::jmin(360, info.getWidth());
        timingLabel.setBounds(info.removeFromRight(timingWidth));
        statusLabel.setBounds(info);

        area.removeFromTop(4);
        graph.setBounds(area);
        patternEditor.setBounds(getLocalBounds());
        kitEditor.setBounds(getLocalBounds());
        optionsDialog.setBounds(getLocalBounds());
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
            midiHitQueue.push(message.getNoteNumber(), juce::Time::getMillisecondCounterHiRes());
    }

private:
    void drainPendingMidiHits() {
        for (const auto& hit : midiHitQueue.takeAll())
            handleIncomingNote(hit.note, hit.timeMs);
    }

    void handleIncomingNote(int note, double hitMs) {
        if (kitEditor.isLearning()) {
            kitEditor.handleMidiNote(note);
            return;
        }

        recordHit(note, hitMs);
    }

    void applyKit(std::vector<drumkick::KitDrum> newKit) {
        kit = drumkick::sanitizeKit(newKit);
        graph.setKit(kit);
        patternEditor.setKit(drumkick::enabledKit(kit));
        kitEditor.setKit(kit);
        settings.setValue("kit", juce::String(drumkick::serializeKit(kit)));
        settings.saveIfNeeded();
    }

    void recordHit(int note, double hitMs) {
        if (graph.isStopped())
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

    void updateStartButton() {
        const auto text = graph.isStopped() ? juce::String("Start") : juce::String("Stop");
        if (startButton.getButtonText() != text)
            startButton.setButtonText(text);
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
        if (graph.isStopped())
            return;

        setMetronomeRunning(! metro.running.load(std::memory_order_relaxed));
    }

    void handleStoppedChanged(bool stoppedNow) {
        if (stoppedNow) {
            metronomeWasRunningBeforeStop = metro.running.load(std::memory_order_relaxed);

            if (metronomeWasRunningBeforeStop)
                setMetronomeRunning(false);
        }
        else {
            if (metronomeWasRunningBeforeStop)
                setMetronomeRunning(true);

            metronomeWasRunningBeforeStop = false;
        }

        updateStartButton();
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
        drainPendingMidiHits();

        double latencyMs = 0.0;

        if (auto* device = deviceManager.getCurrentAudioDevice()) {
            const double sampleRate = device->getCurrentSampleRate();
            const int latencySamples = device->getOutputLatencyInSamples();

            if (sampleRate > 0.0 && latencySamples > 0)
                latencyMs = juce::jlimit(0.0, 500.0, 1000.0 * latencySamples / sampleRate);
        }

        metro.outputLatencyMs.store(latencyMs, std::memory_order_relaxed);

        const double runStart = metro.runStartMs.load(std::memory_order_relaxed);
        if (runStart > 0.0 && runStart != lastRunStartSeen) {
            lastRunStartSeen = runStart;
            gridOriginMs = runStart + latencyMs;
        }

        updateGraphGrid();

        repaint(beatArea);
        updateStartButton();

        const double zoomNow = graph.getVisibleMs();
        if (std::abs(zoomNow - lastSavedZoom) > 0.5) {
            lastSavedZoom = zoomNow;
            settings.setValue("zoom", zoomNow);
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
        lastSavedZoom = drumkick::defaultVisibleMs;
        applyKit(drumkick::defaultKit());

        settings.setValue("bpm", 120.0);
        settings.setValue("meter", drumkick::beatsPerBar);
        settings.setValue("bars", true);
        settings.setValue("zoom", drumkick::defaultVisibleMs);
        settings.removeValue("lanes");
        settings.saveIfNeeded();

       #if JUCE_ANDROID
        clearAndroidSavedMidiDevice();
       #endif

        updateGraphGrid();
        repaint(beatArea);
        graph.repaint();
    }

    juce::File getSessionsDirectory() const {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("sessions");
    }

    void saveSession() {
        const auto dir = getSessionsDirectory();

        if (! dir.createDirectory()) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                   "Save failed",
                                                   "Could not create sessions folder.",
                                                   "OK", this);
            return;
        }

        const auto name = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".js";
        const auto file = dir.getChildFile(name);
        const auto json = graph.serializeSession(static_cast<double>(bpmSlider.getValue()),
                                                 metro.beatsPerBar.load(std::memory_order_relaxed),
                                                 barsMode);

        if (! file.replaceWithText(json)) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                   "Save failed",
                                                   "Could not write " + name,
                                                   "OK", this);
            return;
        }

        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                               "Session saved", name, "OK", this);
    }

    void showLoadMenu() {
        const auto dir = getSessionsDirectory();
        juce::Array<juce::File> files;
        dir.findChildFiles(files, juce::File::findFiles, false, "*.js");

        if (files.isEmpty()) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                                   "Load session",
                                                   "No saved sessions found.",
                                                   "OK", this);
            return;
        }

        std::vector<juce::File> sorted;

        for (const auto& file : files)
            sorted.push_back(file);

        std::sort(sorted.begin(), sorted.end(), [](const juce::File& a, const juce::File& b) {
            return a.getFileName() > b.getFileName();
        });

        juce::PopupMenu menu;

        for (size_t i = 0; i < sorted.size(); ++i)
            menu.addItem(static_cast<int>(i) + 1, sorted[i].getFileName());

        juce::Component::SafePointer<MainComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&loadButton),
                           [safeThis, sorted](int result) {
                               if (safeThis == nullptr || result <= 0
                                   || result > static_cast<int>(sorted.size()))
                                   return;

                               safeThis->loadSessionFile(sorted[static_cast<size_t>(result - 1)]);
                           });
    }

    void loadSessionFile(const juce::File& file) {
        const auto text = file.loadFileAsString();
        double loadedBpm = 120.0;
        int loadedMeter = 4;
        bool loadedBars = true;

        if (! graph.isStopped())
            graph.setStopped(true);

        if (! graph.loadSession(text, loadedBpm, loadedMeter, loadedBars)) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                   "Load failed",
                                                   "Could not read " + file.getFileName(),
                                                   "OK", this);
            return;
        }

        bpmSlider.setValue(juce::jlimit(40.0, 240.0, loadedBpm));
        metro.beatsPerBar.store(loadedMeter == 3 ? 3 : 4, std::memory_order_relaxed);
        meterButton.setButtonText(loadedMeter == 3 ? "3/4" : "4/4");
        barsMode = loadedBars;
        axisButton.setButtonText(barsMode ? "Bars" : "Secs");

        settings.setValue("bpm", bpmSlider.getValue());
        settings.setValue("meter", metro.beatsPerBar.load(std::memory_order_relaxed));
        settings.setValue("bars", barsMode);
        settings.saveIfNeeded();

        updateGraphGrid();
        repaint(beatArea);
        graph.repaint();
        updateStartButton();
    }

    void updateGraphGrid() {
        const double bpm = juce::jlimit(20.0, 400.0, static_cast<double>(bpmSlider.getValue()));
        const double beatMs = 60000.0 / bpm;
        const int beatCount = metro.beatsPerBar.load(std::memory_order_relaxed);
        graph.setGrid(gridOriginMs, beatMs, beatCount, barsMode);
        patternEditor.setGrid(beatMs, beatCount);
    }

    void showPatternEditor(bool shouldShow) {
        const bool mainVisible = ! shouldShow;

        if (shouldShow && optionsDialog.isVisible())
            optionsDialog.close();

        kitEditor.cancelLearning();
        kitEditor.setVisible(false);
        patternEditor.setKit(drumkick::enabledKit(kit));
        patternEditor.setBounds(getLocalBounds());
        patternEditor.setVisible(shouldShow);
        graph.setPatternOverlay(patternEditor.getHits());
        versionLabel.setVisible(mainVisible);
        bpmLabel.setVisible(mainVisible);
        bpmSlider.setVisible(mainVisible);
        metroButton.setVisible(mainVisible);
        startButton.setVisible(mainVisible);
        hamburgerButton.setVisible(mainVisible);
        saveButton.setVisible(mainVisible);
        loadButton.setVisible(mainVisible);
        patternButton.setVisible(mainVisible);
        kitButton.setVisible(mainVisible);
        statusLabel.setVisible(mainVisible);
        timingLabel.setVisible(mainVisible);
        graph.setVisible(mainVisible);

        if (shouldShow)
            patternEditor.toFront(true);
    }

    void showKitEditor(bool shouldShow) {
        const bool mainVisible = ! shouldShow;

        if (shouldShow && optionsDialog.isVisible())
            optionsDialog.close();

        patternEditor.setVisible(false);
        kitEditor.setKit(kit);
        kitEditor.setBounds(getLocalBounds());
        kitEditor.setVisible(shouldShow);
        versionLabel.setVisible(mainVisible);
        bpmLabel.setVisible(mainVisible);
        bpmSlider.setVisible(mainVisible);
        metroButton.setVisible(mainVisible);
        startButton.setVisible(mainVisible);
        hamburgerButton.setVisible(mainVisible);
        saveButton.setVisible(mainVisible);
        loadButton.setVisible(mainVisible);
        patternButton.setVisible(mainVisible);
        kitButton.setVisible(mainVisible);
        statusLabel.setVisible(mainVisible);
        timingLabel.setVisible(mainVisible);
        graph.setVisible(mainVisible);

        if (shouldShow)
            kitEditor.toFront(true);
        else
            kitEditor.cancelLearning();
    }

    SettingsStore settings;
    HitGraph graph;
    juce::Label versionLabel;
    juce::Label bpmLabel;
    juce::Slider bpmSlider;
    MetronomeButton metroButton;
    HamburgerButton hamburgerButton;
    juce::TextButton startButton;
    juce::TextButton meterButton;
    juce::TextButton axisButton;
    juce::TextButton resetButton;
    OptionsDialog optionsDialog { meterButton, axisButton, resetButton };
    juce::TextButton saveButton;
    juce::TextButton loadButton;
    juce::TextButton patternButton;
    juce::TextButton kitButton;
    PatternEditor patternEditor { settings };
    KitEditor kitEditor { settings };
    juce::Label statusLabel;
    juce::Label timingLabel;
    juce::Rectangle<int> beatArea;
    int midiRefreshCountdown = 30;

    double gridOriginMs = 0.0;
    double lastRunStartSeen = 0.0;
    double lastSavedZoom = drumkick::defaultVisibleMs;
    std::vector<drumkick::KitDrum> kit;
    bool barsMode = true;
    bool metronomeWasRunningBeforeStop = false;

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

    bool backButtonPressed() override {
        if (auto* modal = juce::Component::getCurrentlyModalComponent()) {
            modal->exitModalState(0);
            return true;
        }

        return false;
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
