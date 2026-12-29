// HitGraph core logic: session serialization, markers and trimming operations.
#include "HitGraph.h"

#include <algorithm>
#include <limits>

juce::String HitGraph::serializeSession(double bpm, int meter, bool bars) const {
    std::vector<Hit> hitCopy;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        hitCopy = hits;
    }

    // Store event times relative to gridOriginMs so a saved take keeps its bar
    // alignment when reloaded later (wall-clock timestamps are not meaningful).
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

    for (const auto& marker : markers.all()) {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty("time", marker.timeMs - origin);
        obj->setProperty("label", marker.label);
        markersArray.add(juce::var(obj.get()));
    }

    root->setProperty("markers", markersArray);
    return juce::JSON::toString(juce::var(root.get()), false);
}

bool HitGraph::loadSession(const juce::String& json, double& bpmOut, int& meterOut, bool& barsOut) {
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

    std::vector<MarkerTrack::Marker> loadedMarkers;

    if (auto* markersArray = root->getProperty("markers").getArray()) {
        for (const auto& item : *markersArray) {
            auto* obj = item.getDynamicObject();

            if (obj == nullptr)
                continue;

            const double rel = static_cast<double>(obj->getProperty("time"));
            const auto label = obj->getProperty("label").toString();
            loadedMarkers.push_back({ 0, rel, label });
            maxRel = juce::jmax(maxRel, rel);
        }
    }

    const double patternSpan = drumkick::patternLoopDurationMs(patternOverlayHits,
                                                               60000.0 / bpmOut, meterOut);
    const double contentSpan = juce::jmax(maxRel, patternSpan);
    const double anchorEnd = viewEndMs;
    double newOrigin = anchorEnd - contentSpan;

    if (contentSpan > 0.0)
        visibleMs = clampVisibleForComponent(drumkick::visibleMsToFitFromCursor(contentSpan));
    else
        newOrigin = anchorEnd - visibleMs * (2.0 / 3.0);

    viewEndMs = drumkick::cursorViewEndMs(newOrigin, visibleMs);
    stoppedEndMs = juce::jmax(anchorEnd, viewEndMs);

    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        hits.clear();

        for (const auto& loaded : loadedHits)
            hits.push_back({ loaded.note, newOrigin + loaded.relTimeMs });

        std::sort(hits.begin(), hits.end(),
                  [](const Hit& a, const Hit& b) { return a.timeMs < b.timeMs; });
    }

    for (auto& loaded : loadedMarkers)
        loaded.timeMs += newOrigin;

    markers.replaceLoaded(std::move(loadedMarkers));
    gridOriginMs = newOrigin;

    if (onTimeOriginChanged)
        onTimeOriginChanged(newOrigin);

    repaint();
    return true;
}

void HitGraph::deleteBefore(int index) {
    if (index < 0 || index >= markers.count())
        return;

    const double markerTime = markers.at(static_cast<size_t>(index)).timeMs;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [markerTime](const Hit& hit) { return hit.timeMs < markerTime; }),
                   hits.end());
    }

    markers.eraseBefore(index);

    // The old origin was probably one of the deleted events; recompute it from
    // the earliest remaining hit/marker so the grid stays attached to content.
    double origin = std::numeric_limits<double>::max();
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);

        for (const auto& hit : hits)
            origin = juce::jmin(origin, hit.timeMs);
    }

    for (const auto& marker : markers.all())
        origin = juce::jmin(origin, marker.timeMs);

    if (origin < std::numeric_limits<double>::max()) {
        gridOriginMs = origin;

        if (onTimeOriginChanged)
            onTimeOriginChanged(origin);
    }

    repaint();
}

void HitGraph::deleteAfter(int index) {
    if (index < 0 || index >= markers.count())
        return;

    const double markerTime = markers.at(static_cast<size_t>(index)).timeMs;
    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [markerTime](const Hit& hit) { return hit.timeMs > markerTime; }),
                   hits.end());
    }

    markers.eraseAfter(index);
    repaint();
}

void HitGraph::openMarkerDialog(int index) {
    markers.openDialog(this, index, [this](int i) { deleteBefore(i); },
                       [this](int i) { deleteAfter(i); }, [this] { repaint(); });
}
