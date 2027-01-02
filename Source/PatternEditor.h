// Pattern editor overlay for editing a single-bar 1/16 drum pattern.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>

#include "DrumLogic.h"
#include "SettingsStore.h"
#include "TimelineGraph.h"
#include "TimelineMarkers.h"
#include "UiComponents.h"

class PatternEditor : public TimelineGraphComponent
{
public:
    explicit PatternEditor(SettingsStore& settingsToUse) : settings(settingsToUse) {
        brandLogo.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(brandLogo);

        loadButton.setButtonText("Load");
        loadButton.onClick = [this] { chooseLoadFile(); };
        addAndMakeVisible(loadButton);

        saveButton.setButtonText("Save");
        stylePrimaryButton(saveButton);
        saveButton.onClick = [this] { saveToCurrentOrPrompt(); };
        addAndMakeVisible(saveButton);

        saveAsButton.setButtonText("Save As");
        saveAsButton.onClick = [this] { chooseSaveAsFile(); };
        addAndMakeVisible(saveAsButton);

        clearButton.setButtonText("Clear");
        clearButton.onClick = [this] { clearPattern(); };
        addAndMakeVisible(clearButton);

        gridButton.setButtonText(patternGridButtonLabel(gridQuantum));
        gridButton.onClick = [this] {
            showPatternGridMenu(gridButton, gridQuantum, [this](int quantum) {
                if (onGridQuantumChanged)
                    onGridQuantumChanged(quantum);
                else
                    setGridQuantum(quantum);
            });
        };
        addAndMakeVisible(gridButton);

        importSessionButton.setButtonText("Import Session");
        importSessionButton.onClick = [this] { chooseImportSessionFile(); };
        addAndMakeVisible(importSessionButton);

        doneButton.setButtonText("Done");
        doneButton.onClick = [this] {
            if (onDone)
                onDone();
        };
        addAndMakeVisible(doneButton);
    }

    std::function<void()> onDone;
    std::function<void()> onHitsChanged;
    std::function<void()> onPatternLoaded;
    std::function<void(int)> onGridQuantumChanged;

    void setKit(const std::vector<drumkick::KitDrum>& newKit) {
        // Hits are intentionally kept when their drum disappears from the kit;
        // they are just not rendered/clicked until a matching note is enabled.
        kit = newKit;
        repaint();
    }

    void setGrid(double newBeatMs, int newBeatsPerBar) {
        newBeatMs = juce::jmax(1.0, newBeatMs);
        newBeatsPerBar = juce::jmax(1, newBeatsPerBar);

        if (gridBeatMs == newBeatMs && gridBeatsPerBar == newBeatsPerBar)
            return;

        if (gridBeatMs > 0.0 && gridBeatMs != newBeatMs)
            markers.scaleTimes(newBeatMs / gridBeatMs);

        gridBeatMs = newBeatMs;
        gridBeatsPerBar = newBeatsPerBar;

        if (! viewInitialised) {
            viewInitialised = true;
            visibleMs = clampVisibleForComponent(
                drumkick::visibleMsToFitFromCursor(gridBeatMs * gridBeatsPerBar));
            viewEndMs = drumkick::cursorViewEndMs(0.0, visibleMs);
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

    int getGridQuantum() const {
        return gridQuantum;
    }

    void setGridQuantum(int newQuantum) {
        newQuantum = drumkick::normalizePatternGridQuantum(newQuantum);

        if (gridQuantum == newQuantum)
            return;

        gridQuantum = newQuantum;
        gridButton.setButtonText(patternGridButtonLabel(gridQuantum));
        repaint();
    }

    void resetZoom() override {
        fitViewToPattern();
    }

    bool loadPreviousPattern() {
        const auto saved = settings.getValue("lastPattern", "");

        if (saved.isEmpty() || ! loadPattern(saved))
            return false;

        const auto savedFile = settings.getValue("lastPatternFile", "");

        if (savedFile.isNotEmpty()) {
            const juce::File file(savedFile);

            if (file.existsAsFile())
                currentFile = file;
        }

        dirty = settings.getBoolValue("lastPatternDirty", false)
                || currentFile == juce::File();
        repaint();
        return true;
    }

    juce::String getStatusName() const {
        const bool starred = dirty && (! hits.empty() || markers.count() > 0);

        if (currentFile != juce::File())
            return currentFile.getFileName() + (starred ? " *" : "");

        if (starred)
            return "unsaved *";

        return "none";
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(graphBackgroundColour);

        g.setColour(textColour);
        g.setFont(juce::Font(juce::FontOptions(16.0f)).boldened());
        g.drawText("DrumKick", 44, 12, 76, 48, juce::Justification::centredLeft);

        g.setFont(juce::Font(juce::FontOptions(17.0f)).boldened());
        juce::String title = "Pattern";

        if (currentFile != juce::File())
            title += " - " + currentFile.getFileName();

        if (dirty && (! hits.empty() || markers.count() > 0))
            title += " *";

        g.drawText(title, titleArea, juce::Justification::centred);

        const auto graphArea = getGraphArea();
        const auto geometry = getGeometry();
        const float graphX = geometry.getX();
        const float graphW = geometry.getWidth();
        const float graphTop = geometry.getY();
        const float graphH = geometry.getHeight();
        const int laneCount = static_cast<int>(kit.size());
        const float rowH = graphRowHeightFor(graphH, laneCount);
        const float axisY = graphAxisYFor(graphTop, graphH, rowH, laneCount);

        g.setColour(borderColour);
        g.drawRect(graphX, graphTop, graphW, graphH, 1.0f);

        if (laneCount == 0) {
            g.setColour(accentColour);
            g.setFont(15.0f);
            g.drawText("No drums in kit", static_cast<int>(graphX), static_cast<int>(graphTop),
                       static_cast<int>(graphW), static_cast<int>(graphH),
                       juce::Justification::centred);
            return;
        }

        drawTimelineGrid(g, geometry, axisY, viewEndMs, visibleMs,
                         { 0.0, gridBeatMs, gridBeatsPerBar, true, gridQuantum });

        const float labelFontSize = rowH >= 18.0f ? 14.0f : (rowH >= 12.0f ? 12.0f : 10.0f);
        const int labelX = graphArea.getX() + 4;
        const int labelW = static_cast<int>(graphX) - graphArea.getX() - 12;

        for (int row = 0; row < laneCount; ++row) {
            const float y = graphTop + static_cast<float>(row) * rowH;
            g.setColour(panelBackgroundColour);
            g.drawHorizontalLine(juce::roundToInt(y + rowH * 0.5f), graphX, graphX + graphW);
            g.setColour(textColour);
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

        markers.draw(g, { geometry, axisY, rowH, viewEndMs, visibleMs, gridBeatMs, true });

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
        brandLogo.setBounds(top.removeFromLeft(28).withSizeKeepingCentre(28, 28));
        top.removeFromLeft(4);
        top.removeFromLeft(76);
        top.removeFromLeft(12);
        doneButton.setBounds(top.removeFromRight(84).reduced(0, 8));
        top.removeFromRight(6);
        clearButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        gridButton.setBounds(top.removeFromRight(96).reduced(0, 8));
        top.removeFromRight(6);
        saveAsButton.setBounds(top.removeFromRight(76).reduced(0, 8));
        top.removeFromRight(6);
        saveButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        loadButton.setBounds(top.removeFromRight(64).reduced(0, 8));
        top.removeFromRight(6);
        importSessionButton.setBounds(top.removeFromRight(116).reduced(0, 8));
        top.removeFromRight(12);
        titleArea = top;
    }

private:
    void handleGraphTap(const juce::Point<float>& pos) override {
        const auto geometry = getGeometry();
        const float graphX = geometry.getX();
        const float graphW = geometry.getWidth();
        const float graphRight = graphX + graphW;

        const int markerLabel = markers.hitTestLabel(pos);

        if (markerLabel >= 0) {
            openMarkerDialog(markerLabel);
            return;
        }

        const int laneCount = static_cast<int>(kit.size());
        const float rowH = graphRowHeightFor(geometry.getHeight(), laneCount);
        const float axisY = graphAxisYFor(geometry.getY(), geometry.getHeight(), rowH, laneCount);
        const bool insideGraphX = pos.x >= graphX && pos.x <= graphRight;

        if (insideGraphX && pos.y >= geometry.getY() && pos.y <= axisY) {
            const int markerLine = markers.hitTestLine(pos.x, viewEndMs, visibleMs, geometry);

            if (markerLine >= 0) {
                markers.toggleSelection(static_cast<size_t>(markerLine));
                repaint();
                return;
            }
        }

        const double clickTimeMs = xToTimeMs(pos.x);
        const double startToleranceMs = 16.0 / graphW * visibleMs;

        if (clickTimeMs < -startToleranceMs)
            return;

        const int row = laneIndexAtY(pos.y);

        if (row >= 0 && pos.x <= graphRight) {
            toggleHit(kit[static_cast<size_t>(row)].note, clickTimeMs);
            repaint();
            return;
        }

        if (! insideGraphX || pos.y < geometry.getY() || pos.y > getGraphArea().getBottom())
            return;

        const double snapOffsetMs = 8.0 / graphW * visibleMs;
        const double markerTime = juce::jmax(
            0.0, drumkick::snapToPatternGridMs(xToTimeMs(pos.x), 0.0, gridBeatMs,
                                               gridQuantum, snapOffsetMs));
        markers.add(markerTime);
        markDirty();
    }

    double clampVisibleForComponent(double ms) const override {
        return drumkick::clampVisibleMs(ms);
    }

    double constrainViewEnd(double endMs, double visible) const override {
        return juce::jmax(drumkick::cursorViewEndMs(0.0, visible), endMs);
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

    void toggleHit(int note, double clickTimeMs) {
        if (note < 0 || note >= 128)
            return;

        const auto geometry = getGeometry();
        const double toleranceMs = 14.0 / juce::jmax(1.0f, geometry.getWidth()) * visibleMs;
        auto nearest = hits.end();
        double bestDistance = toleranceMs;

        for (auto it = hits.begin(); it != hits.end(); ++it) {
            if (it->note != note)
                continue;

            const double hitMs = drumkick::patternStepToTimeMs(it->step, 0.0, gridBeatMs);
            const double distance = std::abs(hitMs - clickTimeMs);

            if (distance <= bestDistance) {
                bestDistance = distance;
                nearest = it;
            }
        }

        if (nearest != hits.end()) {
            hits.erase(nearest);
        }
        else {
            const int step = drumkick::patternSnapStep(
                drumkick::patternStepAtTimeMs(clickTimeMs, 0.0, gridBeatMs), gridQuantum);

            if (step < 0 || step >= drumkick::patternClickStepCapacity)
                return;

            hits.push_back({ note, step });
        }

        markDirty();

        if (onHitsChanged)
            onHitsChanged();
    }

    void markDirty() {
        dirty = true;
        persistPreviousPattern();
        repaint();
    }

    void persistPreviousPattern() {
        settings.setValue("lastPattern", serializePattern());
        settings.setValue("lastPatternFile", currentFile.getFullPathName());
        settings.setValue("lastPatternDirty", dirty);
        settings.saveIfNeeded();
    }

    void openMarkerDialog(int index) {
        const auto before = serializePattern();
        markers.openDialog(
            this, index, [this](int i) { deleteBeforeMarker(i); },
            [this](int i) { deleteAfterMarker(i); }, [this, before] {
                if (serializePattern() != before)
                    markDirty();
                else
                    repaint();
            });
    }

    void deleteBeforeMarker(int index) {
        if (index < 0 || index >= markers.count())
            return;

        const double markerTime = markers.at(static_cast<size_t>(index)).timeMs;
        const size_t oldSize = hits.size();
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [this, markerTime](const drumkick::PatternHit& hit) {
                                      return drumkick::patternStepToTimeMs(hit.step, 0.0, gridBeatMs)
                                             < markerTime;
                                  }),
                   hits.end());
        markers.eraseBefore(index);

        markDirty();

        if (hits.size() != oldSize && onHitsChanged)
            onHitsChanged();
    }

    void deleteAfterMarker(int index) {
        if (index < 0 || index >= markers.count())
            return;

        const double markerTime = markers.at(static_cast<size_t>(index)).timeMs;
        const size_t oldSize = hits.size();
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [this, markerTime](const drumkick::PatternHit& hit) {
                                      return drumkick::patternStepToTimeMs(hit.step, 0.0, gridBeatMs)
                                             > markerTime;
                                  }),
                   hits.end());
        markers.eraseAfter(index);

        markDirty();

        if (hits.size() != oldSize && onHitsChanged)
            onHitsChanged();
    }

    void fitViewToPattern() {
        // Resize the timeline to the full loop (rounded up to whole bars).
        int maxStep = -1;

        for (const auto& hit : hits)
            maxStep = juce::jmax(maxStep, hit.step);

        const double stepMs = gridBeatMs / static_cast<double>(drumkick::patternStepsPerBeat);

        if (stepMs > 0.0)
            for (const auto& marker : markers.all())
                maxStep = juce::jmax(maxStep,
                                     static_cast<int>(std::ceil(marker.timeMs / stepMs - 1e-9)));

        const int stepsPerBar = juce::jmax(1, gridBeatsPerBar) * drumkick::patternStepsPerBeat;
        const int loopSteps = drumkick::patternLoopSteps(maxStep, stepsPerBar);
        const double durationMs = static_cast<double>(loopSteps) * stepMs;

        visibleMs = clampVisibleForComponent(drumkick::visibleMsToFitFromCursor(durationMs));
        viewEndMs = drumkick::cursorViewEndMs(0.0, visibleMs);
        repaint();
    }

    juce::String serializePattern() const {
        juce::DynamicObject::Ptr root = new juce::DynamicObject();
        root->setProperty("format", "DrumKickPattern");
        root->setProperty("version", 2);

        juce::Array<juce::var> hitsArray;
        hitsArray.ensureStorageAllocated(static_cast<int>(hits.size()));

        for (const auto& hit : hits) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty("note", hit.note);
            obj->setProperty("step", hit.step);
            hitsArray.add(juce::var(obj.get()));
        }

        root->setProperty("hits", hitsArray);

        juce::Array<juce::var> markersArray;
        const double stepMs = gridBeatMs / static_cast<double>(drumkick::patternStepsPerBeat);

        for (const auto& marker : markers.all()) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty("step", stepMs > 0.0 ? marker.timeMs / stepMs : 0.0);
            obj->setProperty("label", marker.label);
            markersArray.add(juce::var(obj.get()));
        }

        root->setProperty("markers", markersArray);
        return juce::JSON::toString(juce::var(root.get()), false);
    }

    bool loadPattern(const juce::String& json) {
        const auto parsed = juce::JSON::parse(json);
        auto* root = parsed.getDynamicObject();

        const int version = static_cast<int>(root != nullptr
                                                 ? root->getProperty("version")
                                                 : juce::var());
        if (root == nullptr || root->getProperty("format").toString() != "DrumKickPattern"
            || (version != 1 && version != 2))
            return false;

        const int stepScale = drumkick::patternStepScaleForVersion(version);
        std::vector<drumkick::PatternHit> loadedHits;

        if (auto* hitsArray = root->getProperty("hits").getArray()) {
            for (const auto& item : *hitsArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const int note = static_cast<int>(obj->getProperty("note"));
                const long long rawStep = static_cast<long long>(obj->getProperty("step"));
                const long long scaledStep = rawStep * stepScale;

                // Malformed/out-of-range entries are skipped rather than failing
                // the whole file; duplicate note/step cells are collapsed.
                if (note < 0 || note >= 128 || rawStep < 0
                    || scaledStep >= drumkick::patternClickStepCapacity)
                    continue;

                const int step = static_cast<int>(scaledStep);

                const bool duplicate = std::any_of(
                    loadedHits.begin(), loadedHits.end(),
                    [note, step](const drumkick::PatternHit& hit) {
                        return hit.note == note && hit.step == step;
                    });
                if (! duplicate)
                    loadedHits.push_back({ note, step });
            }
        }

        std::vector<MarkerTrack::Marker> loadedMarkers;
        const double stepMs = gridBeatMs / static_cast<double>(drumkick::patternStepsPerBeat);

        if (auto* markersArray = root->getProperty("markers").getArray()) {
            for (const auto& item : *markersArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const auto stepVar = obj->getProperty("step");
                const double step = static_cast<double>(stepVar);

                if (stepVar.isVoid() || ! std::isfinite(step) || step < 0.0 || stepMs <= 0.0)
                    continue;

                const auto label = obj->getProperty("label").toString();
                loadedMarkers.push_back({ 0, step * static_cast<double>(stepScale) * stepMs, label });
            }
        }

        hits = std::move(loadedHits);
        markers.replaceLoaded(std::move(loadedMarkers));
        dirty = false;
        fitViewToPattern();

        if (onHitsChanged)
            onHitsChanged();

        if (onPatternLoaded)
            onPatternLoaded();

        return true;
    }

    void clearPattern() {
        hits.clear();
        markers.clear();
        markDirty();

        if (onHitsChanged)
            onHitsChanged();
    }

    bool importSession(const juce::String& json) {
        const auto parsed = juce::JSON::parse(json);
        auto* root = parsed.getDynamicObject();

        if (root == nullptr || root->getProperty("format").toString() != "DrumKickSession")
            return false;

        const auto bpmVar = root->getProperty("bpm");
        const double bpm = juce::jlimit(40.0, 240.0,
                                        bpmVar.isVoid() ? 120.0 : static_cast<double>(bpmVar));
        const double beatMs = 60000.0 / bpm;
        std::vector<drumkick::PatternHit> importedHits;

        if (auto* notesArray = root->getProperty("notes").getArray()) {
            for (const auto& item : *notesArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const int note = static_cast<int>(obj->getProperty("note"));
                const auto timeVar = obj->getProperty("time");
                const double relTimeMs = static_cast<double>(timeVar);

                if (note < 0 || note >= 128 || timeVar.isVoid() || ! std::isfinite(relTimeMs))
                    continue;

                const int step = drumkick::patternSnapStep(
                    drumkick::patternStepAtTimeMs(relTimeMs, 0.0, beatMs), gridQuantum);

                if (step < 0 || step >= drumkick::patternClickStepCapacity)
                    continue;

                const bool duplicate = std::any_of(
                    importedHits.begin(), importedHits.end(),
                    [note, step](const drumkick::PatternHit& hit) {
                        return hit.note == note && hit.step == step;
                    });

                if (! duplicate)
                    importedHits.push_back({ note, step });
            }
        }

        hits = std::move(importedHits);
        currentFile = juce::File();
        dirty = true;
        persistPreviousPattern();
        fitViewToPattern();

        if (onHitsChanged)
            onHitsChanged();

        if (onPatternLoaded)
            onPatternLoaded();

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

    void saveToFile(const juce::File& file) {
        if (! file.replaceWithText(serializePattern())) {
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::WarningIcon, "Save failed",
                "Could not write " + file.getFileName(), "OK", this);
            return;
        }

        currentFile = file;
        dirty = false;
        persistPreviousPattern();
        repaint();
    }

    void saveToCurrentOrPrompt() {
        if (currentFile == juce::File()) {
            chooseSaveAsFile();
            return;
        }

        saveToFile(currentFile);
    }

    void chooseSaveAsFile() {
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
                                     safeThis->saveToFile(file);
                                 });
    }

    juce::File sessionsDirectory() const {
        const auto saved = settings.getValue("sessionDirectory", "");

        if (saved.isNotEmpty()) {
            juce::File dir(saved);

            if (dir.isDirectory())
                return dir;
        }

        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("sessions");
    }

    void chooseImportSessionFile() {
        clearPattern();
        const auto dir = sessionsDirectory();
        fileChooser = std::make_unique<juce::FileChooser>("Import session", dir, "*.drumsess",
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

                                     const auto parent = file.getParentDirectory();
                                     safeThis->settings.setValue("sessionDirectory",
                                                                 parent.getFullPathName());
                                     safeThis->settings.saveIfNeeded();

                                     if (! safeThis->importSession(file.loadFileAsString())) {
                                         juce::AlertWindow::showMessageBoxAsync(
                                             juce::MessageBoxIconType::WarningIcon,
                                             "Import failed", "Could not read " + file.getFileName(),
                                             "OK", safeThis.getComponent());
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

                                     if (safeThis->loadPattern(file.loadFileAsString())) {
                                         safeThis->currentFile = file;
                                         safeThis->persistPreviousPattern();
                                         safeThis->repaint();
                                     }
                                     else {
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
    MarkerTrack markers;
    double gridBeatMs = 500.0;
    int gridBeatsPerBar = drumkick::beatsPerBar;
    int gridQuantum = drumkick::defaultPatternGridQuantum;
    bool viewInitialised = false;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::File currentFile;
    bool dirty = false;
    juce::TextButton loadButton;
    juce::TextButton saveButton;
    juce::TextButton saveAsButton;
    juce::TextButton clearButton;
    juce::TextButton gridButton;
    juce::TextButton importSessionButton;
    juce::TextButton doneButton;
    BrandLogo brandLogo;
    juce::Rectangle<int> titleArea;
};
