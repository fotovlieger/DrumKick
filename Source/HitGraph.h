// Main drum-hit graph component declaration: hits, markers and session state.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

#include "DrumLogic.h"
#include "TimelineGraph.h"
#include "UiComponents.h"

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

        // Trim in batches of 4000 so long takes stay bounded without shifting
        // the whole vector on every hit.
        if (hits.size() >= 20000)
            hits.erase(hits.begin(), hits.begin() + 4000);

        hits.push_back({ note, timeMs });
    }

    void setStopped(bool shouldStop) {
        bool changed = false;

        if (shouldStop) {
            if (! stopped.load(std::memory_order_relaxed)) {
                // Anchor the frozen view on the last event rather than "now" so
                // the take doesn't get empty trailing space after stopping.
                const double nowMs = juce::Time::getMillisecondCounterHiRes();
                double lastNoteMs = -1.0;
                {
                    const juce::SpinLock::ScopedLockType lock(hitLock);

                    for (const auto& hit : hits)
                        lastNoteMs = juce::jmax(lastNoteMs, hit.timeMs);
                }

                double endMs = lastNoteMs;

                if (endMs < 0.0)
                    for (const auto& marker : markers)
                        endMs = juce::jmax(endMs, marker.timeMs);

                if (endMs < 0.0)
                    endMs = nowMs;

                viewEndMs = endMs;
                stoppedEndMs = endMs;
                stopped.store(true, std::memory_order_relaxed);
                changed = true;
            }
        }
        else {
            // Starting a fresh take clears hits/markers and resets the time origin.
            if (stopped.exchange(false, std::memory_order_relaxed)) {
                {
                    const juce::SpinLock::ScopedLockType lock(hitLock);
                    hits.clear();
                }

                markers.clear();
                selectedMarkerIds.clear();
                nextMarkerId = 1;
                nextMarkerNumber = 1;
                liveEndMs = juce::Time::getMillisecondCounterHiRes();
                viewEndMs = drumkick::centeredViewEndMs(liveEndMs, visibleMs);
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

    juce::String serializeSession(double bpm, int meter, bool bars) const;

    bool loadSession(const juce::String& json, double& bpmOut, int& meterOut, bool& barsOut);

    void paint(juce::Graphics& g) override;

    bool handleMouseDownCustom(const juce::MouseEvent& e) override {
        const int id = e.source.getIndex();

        // Touching the lane-label column starts a reorder drag instead of a
        // pan/tap. Reordering happens live while dragging.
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
            // A second finger cancels the drag; commit any lanes already moved.
            if (laneDragPointer != -1) {
                laneDragPointer = -1;
                laneDragIndex = -1;

                if (onLanesReordered)
                    onLanesReordered();

                repaint();
            }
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
        return drumkick::centeredViewEndMs(liveEndMs, visibleMs);
    }

private:
    void tick(double frameMs) {
        if (stopped.load(std::memory_order_relaxed))
            return;

        liveEndMs = frameMs;
        viewEndMs = drumkick::centeredViewEndMs(liveEndMs, visibleMs);

        // Prune on a timer rather than per hit; the graph only renders bufferMs.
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
        // Drag indices address only the visible (enabled) lanes, while the kit
        // also stores disabled drums in place; map enabled positions -> kit indices.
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

        // At most two markers stay selected; the oldest selection drops first.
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

    void deleteBefore(int index);

    void deleteAfter(int index);

    void openMarkerDialog(int index);

    void finishMarkerDialog(int index, int result);

    void handleGraphTap(const juce::Point<float>& pos) override;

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
