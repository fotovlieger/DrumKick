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
#include "TimelineMarkers.h"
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

    HitGraph() {
        liveEndMs = juce::Time::getMillisecondCounterHiRes();
        viewEndMs = drumkick::cursorViewEndMs(liveEndMs, visibleMs);
        stoppedEndMs = viewEndMs;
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
                fitStoppedView(juce::Time::getMillisecondCounterHiRes());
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
                liveEndMs = juce::Time::getMillisecondCounterHiRes();
                viewEndMs = drumkick::cursorViewEndMs(liveEndMs, visibleMs);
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

    void fitStoppedViewToContent() {
        fitStoppedView(-1.0);
        repaint();
    }

    void clearSession() {
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);
            hits.clear();
        }

        markers.clear();
        gridOriginMs = juce::Time::getMillisecondCounterHiRes();
        liveEndMs = gridOriginMs;
        fitStoppedView(-1.0);

        if (onTimeOriginChanged)
            onTimeOriginChanged(gridOriginMs);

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

    bool canPan() const override {
        return stopped.load(std::memory_order_relaxed);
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
        return drumkick::cursorViewEndMs(liveEndMs, visibleMs);
    }

private:
    double latestSessionEventMs() const {
        double endMs = -1.0;
        {
            const juce::SpinLock::ScopedLockType lock(hitLock);

            for (const auto& hit : hits)
                endMs = juce::jmax(endMs, hit.timeMs);
        }

        for (const auto& marker : markers.all())
            endMs = juce::jmax(endMs, marker.timeMs);

        return endMs;
    }

    void fitStoppedView(double fallbackEndMs) {
        const double patternSpan = drumkick::patternLoopDurationMs(patternOverlayHits, beatMs,
                                                                   gridBeatsPerBar);
        const double patternEnd = patternSpan > 0.0 ? gridOriginMs + patternSpan : -1.0;
        double contentEnd = juce::jmax(latestSessionEventMs(), patternEnd);
        const bool hasContent = contentEnd >= 0.0;

        if (! hasContent)
            contentEnd = fallbackEndMs;

        if (hasContent && contentEnd > gridOriginMs)
            visibleMs = clampVisibleForComponent(
                drumkick::visibleMsToFitFromCursor(contentEnd - gridOriginMs));

        viewEndMs = drumkick::cursorViewEndMs(gridOriginMs, visibleMs);
        stoppedEndMs = hasContent || fallbackEndMs >= 0.0 ? juce::jmax(contentEnd, viewEndMs)
                                                          : viewEndMs;
    }

    void tick(double frameMs) {
        if (stopped.load(std::memory_order_relaxed))
            return;

        liveEndMs = frameMs;
        viewEndMs = drumkick::cursorViewEndMs(liveEndMs, visibleMs);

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

    void deleteBefore(int index);

    void deleteAfter(int index);

    void openMarkerDialog(int index);

    void handleGraphTap(const juce::Point<float>& pos) override;

    mutable juce::SpinLock hitLock;
    std::vector<Hit> hits;
    std::vector<drumkick::KitDrum> kit;
    std::vector<Hit> visibleScratch;
    std::vector<drumkick::KitDrum> lanesScratch;
    std::vector<double> lastHitTimeScratch;
    std::vector<float> lastHitXScratch;

    MarkerTrack markers;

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
