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

    for (const auto& marker : markers) {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty("time", marker.timeMs - origin);
        obj->setProperty("label", marker.label);
        markersArray.add(juce::var(obj.get()));
    }

    root->setProperty("markers", markersArray);
    return juce::JSON::toString(juce::var(root.get()), true);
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

    // maxRel is the span from origin to the last event; anchoring the origin to
    // viewEndMs - maxRel makes the whole take fill the view ending at the current edge.
    const double newOrigin = viewEndMs - maxRel;
    stoppedEndMs = viewEndMs;

    if (maxRel > 0.0)
        visibleMs = clampVisibleForComponent(maxRel);

    {
        const juce::SpinLock::ScopedLockType lock(hitLock);
        hits.clear();

        for (const auto& loaded : loadedHits)
            hits.push_back({ loaded.note, newOrigin + loaded.relTimeMs });

        std::sort(hits.begin(), hits.end(),
                  [](const Hit& a, const Hit& b) { return a.timeMs < b.timeMs; });
    }

    markers.clear();
    nextMarkerId = 1;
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

void HitGraph::deleteBefore(int index) {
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

    // The old origin was probably one of the deleted events; recompute it from
    // the earliest remaining hit/marker so the grid stays attached to content.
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

void HitGraph::deleteAfter(int index) {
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

void HitGraph::openMarkerDialog(int index) {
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

    // deleteWhenDismissed=false: markerDialog owns the window and
    // finishMarkerDialog() deletes it once the modal callback fires.
    juce::Component::SafePointer<HitGraph> safeThis(this);
    markerDialog->enterModalState(true,
                                  juce::ModalCallbackFunction::create([safeThis, index](int result) {
                                      if (safeThis == nullptr)
                                          return;

                                      safeThis->finishMarkerDialog(index, result);
                                  }),
                                  false);
}

void HitGraph::finishMarkerDialog(int index, int result) {
    if (markerDialog == nullptr)
        return;

    const auto text = markerDialog->getTextEditorContents("label").trim();
    markerDialog.reset();

    if (index < 0 || index >= static_cast<int>(markers.size())) {
        repaint();
        return;
    }

    // AlertWindow result codes: 1=OK, 2=Delete, 3=Delete before, 4=Delete after.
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
