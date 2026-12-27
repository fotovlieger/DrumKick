#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "DrumLogic.h"

inline void drawIntervalArrow(juce::Graphics& g, float fromX, float toX, bool pointsLeft, float y) {
    g.drawLine(fromX, y, toX, y, 1.2f);
    const float dir = pointsLeft ? 1.0f : -1.0f;
    g.drawLine(toX, y, toX + dir * 3.5f, y - 2.5f, 1.2f);
    g.drawLine(toX, y, toX + dir * 3.5f, y + 2.5f, 1.2f);
}

inline void drawIntervalLabel(juce::Graphics& g, const juce::Font& font,
                              float x1, float x2, double deltaMs, float y, float clearance,
                              juce::Colour arrowColour, juce::Colour textColour,
                              double beatMs, bool barsMode, float graphX, float graphW) {
    if (deltaMs <= 0.0)
        return;

    if (x1 < graphX + 2.0f || x2 > graphX + graphW - 2.0f)
        return;

    const double beatMsSafe = juce::jmax(1.0, beatMs);
    const juce::String text = barsMode
                                  ? juce::String(drumkick::formatNoteInterval(deltaMs, beatMsSafe))
                                  : juce::String(drumkick::formatSecondsInterval(deltaMs));
    const float textW = juce::GlyphArrangement::getStringWidth(font, text);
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
    drawIntervalArrow(g, leftArrowStart, leftArrowEnd, true, y);
    drawIntervalArrow(g, rightArrowStart, rightArrowEnd, false, y);

    g.setColour(juce::Colour(0xff15171c));
    g.fillRect(juce::Rectangle<float>(labelLeft - 2.0f, y - 7.0f, textW + 4.0f, 14.0f));
    g.setColour(textColour);
    g.setFont(font);
    g.drawText(text, juce::roundToInt(labelLeft), juce::roundToInt(y - 7.0f),
               juce::jmax(1, juce::roundToInt(textW) + 1), 14, juce::Justification::centred);
}

class MarkerTrack {
public:
    struct Marker {
        int id;
        double timeMs;
        juce::String label;
    };

    struct DrawConfig {
        juce::Rectangle<float> geometry;
        float axisY = 0.0f;
        float rowH = 0.0f;
        double viewEndMs = 0.0;
        double visibleMs = 1.0;
        double beatMs = 500.0;
        bool barsMode = true;
    };

    const std::vector<Marker>& all() const {
        return items;
    }

    int count() const {
        return static_cast<int>(items.size());
    }

    const Marker& at(size_t index) const {
        return items[index];
    }

    void clear() {
        items.clear();
        labelBounds.clear();
        selectedIds.clear();
        nextId = 1;
        nextNumber = 1;
    }

    void add(double timeMs) {
        auto it = std::lower_bound(items.begin(), items.end(), timeMs,
                                   [](const Marker& marker, double t) { return marker.timeMs < t; });
        items.insert(it, { nextId++, timeMs, "M" + juce::String(nextNumber++) });
        selectedIds.clear();
        labelBounds.clear();
    }

    void replaceLoaded(std::vector<Marker> loaded) {
        std::sort(loaded.begin(), loaded.end(),
                  [](const Marker& a, const Marker& b) { return a.timeMs < b.timeMs; });
        items.clear();
        nextId = 1;

        for (auto& marker : loaded) {
            marker.id = nextId++;

            if (marker.label.isEmpty())
                marker.label = "M";

            items.push_back(std::move(marker));
        }

        selectedIds.clear();
        labelBounds.clear();
        nextNumber = static_cast<int>(items.size()) + 1;
    }

    void scaleTimes(double factor) {
        for (auto& marker : items)
            marker.timeMs *= factor;
    }

    void eraseBefore(int index) {
        if (index < 0 || index >= count())
            return;

        const double markerTime = items[static_cast<size_t>(index)].timeMs;
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [markerTime](const Marker& marker) {
                                       return marker.timeMs < markerTime;
                                   }),
                    items.end());
        selectedIds.clear();
        labelBounds.clear();
    }

    void eraseAfter(int index) {
        if (index < 0 || index >= count())
            return;

        const double markerTime = items[static_cast<size_t>(index)].timeMs;
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [markerTime](const Marker& marker) {
                                       return marker.timeMs > markerTime;
                                   }),
                    items.end());
        selectedIds.clear();
        labelBounds.clear();
    }

    bool isSelected(size_t index) const {
        if (index >= items.size())
            return false;

        const int id = items[index].id;
        return std::find(selectedIds.begin(), selectedIds.end(), id) != selectedIds.end();
    }

    void toggleSelection(size_t index) {
        if (index >= items.size())
            return;

        const int id = items[index].id;
        auto it = std::find(selectedIds.begin(), selectedIds.end(), id);

        if (it != selectedIds.end()) {
            selectedIds.erase(it);
        }
        else {
            if (selectedIds.size() >= 2)
                selectedIds.erase(selectedIds.begin());

            selectedIds.push_back(id);
        }
    }

    void pruneSelection() {
        selectedIds.erase(
            std::remove_if(selectedIds.begin(), selectedIds.end(), [this](int id) {
                return std::none_of(items.begin(), items.end(),
                                    [id](const Marker& marker) { return marker.id == id; });
            }),
            selectedIds.end());
    }

    int hitTestLabel(const juce::Point<float>& pos) const {
        for (size_t i = 0; i < labelBounds.size() && i < items.size(); ++i)
            if (labelBounds[i].contains(pos))
                return static_cast<int>(i);

        return -1;
    }

    int hitTestLine(float x, double viewEndMs, double visibleMs,
                    const juce::Rectangle<float>& geometry, float tolerance = 10.0f) const {
        for (size_t i = 0; i < items.size(); ++i) {
            const float markerX = drumkick::timeToX(items[i].timeMs, viewEndMs, visibleMs,
                                                    geometry.getX(), geometry.getWidth());

            if (std::abs(x - markerX) <= tolerance)
                return static_cast<int>(i);
        }

        return -1;
    }

    void openDialog(juce::Component* owner, int index,
                    std::function<void(int)> onDeleteBefore,
                    std::function<void(int)> onDeleteAfter,
                    std::function<void()> onChanged) {
        if (index < 0 || index >= count() || dialog != nullptr)
            return;

        auto window = std::make_unique<juce::AlertWindow>(
            "Edit marker", "Marker label", juce::MessageBoxIconType::NoIcon, owner);
        window->addTextEditor("label", items[static_cast<size_t>(index)].label);
        window->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        window->addButton("Delete", 2);
        window->addButton("Delete before", 3);
        window->addButton("Delete after", 4);
        window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        dialog = std::move(window);

        juce::Component::SafePointer<juce::Component> safeOwner(owner);
        dialog->enterModalState(
            true,
            juce::ModalCallbackFunction::create(
                [this, safeOwner, index, onDeleteBefore, onDeleteAfter, onChanged](int result) {
                    if (safeOwner == nullptr)
                        return;

                    finishDialog(index, result, onDeleteBefore, onDeleteAfter, onChanged);
                }),
            false);
    }

    void draw(juce::Graphics& g, const DrawConfig& config) {
        const float graphX = config.geometry.getX();
        const float graphW = config.geometry.getWidth();
        const float graphTop = config.geometry.getY();
        const auto xForTime = [&](double t) {
            return drumkick::timeToX(t, config.viewEndMs, config.visibleMs, graphX, graphW);
        };
        const float intervalFontSize = config.rowH >= 28.0f ? 10.0f : 9.0f;
        const juce::Font intervalFont { juce::FontOptions(intervalFontSize) };

        labelBounds.assign(items.size(), {});

        for (size_t i = 0; i < items.size(); ++i) {
            const float x = xForTime(items[i].timeMs);

            if (x < graphX || x > graphX + graphW)
                continue;

            const bool selected = isSelected(i);
            const float lineWidth = selected ? 2.0f : 1.0f;
            g.setColour(selected ? juce::Colour(0xffffd166) : juce::Colour(0xffd9a441));
            g.fillRect(x - lineWidth * 0.5f, graphTop, lineWidth, config.axisY - graphTop);

            const auto& label = items[i].label.isNotEmpty() ? items[i].label : juce::String("M");
            const float textW = juce::GlyphArrangement::getStringWidth(intervalFont, label);
            const float boxW = textW + 10.0f;
            const float boxH = 15.0f;
            const float boxX = juce::jlimit(graphX, juce::jmax(graphX, graphX + graphW - boxW),
                                            x - boxW * 0.5f);
            const juce::Rectangle<float> box(boxX, config.axisY + 19.0f, boxW, boxH);
            labelBounds[i] = box.expanded(7.0f, 6.0f);

            g.setColour(selected ? juce::Colour(0xff3a2c12) : juce::Colour(0xff20242c));
            g.fillRoundedRectangle(box, 3.0f);
            g.setColour(selected ? juce::Colour(0xffffb84d) : juce::Colour(0xff5f6b82));
            g.drawRoundedRectangle(box, 3.0f, 1.0f);
            g.setColour(selected ? juce::Colour(0xffffffff) : juce::Colour(0xffe6eaf0));
            g.setFont(intervalFont);
            g.drawText(label, box.toNearestInt(), juce::Justification::centred);
        }

        for (size_t i = 0; i + 1 < items.size(); ++i) {
            const float x1 = xForTime(items[i].timeMs);
            const float x2 = xForTime(items[i + 1].timeMs);
            drawIntervalLabel(g, intervalFont, x1, x2, items[i + 1].timeMs - items[i].timeMs,
                              config.axisY - 8.0f, 4.0f, juce::Colour(0xff9aa6ba),
                              juce::Colour(0xfff2f5fa), config.beatMs, config.barsMode, graphX,
                              graphW);
        }

        if (selectedIds.size() == 2) {
            int first = -1;
            int second = -1;

            for (size_t i = 0; i < items.size(); ++i) {
                if (! isSelected(i))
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
                const auto& a = items[static_cast<size_t>(first)];
                const auto& b = items[static_cast<size_t>(second)];
                const float x1 = xForTime(a.timeMs);
                const float x2 = xForTime(b.timeMs);
                drawIntervalLabel(g, intervalFont, x1, x2, b.timeMs - a.timeMs,
                                  config.axisY - 8.0f - config.rowH / 3.0f, 4.0f,
                                  juce::Colour(0xffffd166), juce::Colour(0xffffd166),
                                  config.beatMs, config.barsMode, graphX, graphW);
            }
        }
    }

private:
    void finishDialog(int index, int result,
                      const std::function<void(int)>& onDeleteBefore,
                      const std::function<void(int)>& onDeleteAfter,
                      const std::function<void()>& onChanged) {
        if (dialog == nullptr)
            return;

        const auto text = dialog->getTextEditorContents("label").trim();
        dialog.reset();

        if (index < 0 || index >= count()) {
            if (onChanged)
                onChanged();

            return;
        }

        if (result == 1 || result == 3 || result == 4)
            items[static_cast<size_t>(index)].label = text.isNotEmpty() ? text : juce::String("M");

        if (result == 2) {
            items.erase(items.begin() + index);
            pruneSelection();
        }
        else if (result == 3) {
            if (onDeleteBefore)
                onDeleteBefore(index);
        }
        else if (result == 4) {
            if (onDeleteAfter)
                onDeleteAfter(index);
        }

        if (onChanged)
            onChanged();
    }

    std::vector<Marker> items;
    std::vector<juce::Rectangle<float>> labelBounds;
    std::vector<int> selectedIds;
    int nextId = 1;
    int nextNumber = 1;
    std::unique_ptr<juce::AlertWindow> dialog;
};
