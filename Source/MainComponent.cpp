// MainComponent UI construction, layout, sessions, kit updates and editor switching.
#include "MainComponent.h"

#include "FileLibrary.h"

#include <algorithm>
#include <cmath>

#ifndef JUCE_APPLICATION_VERSION_STRING
#define JUCE_APPLICATION_VERSION_STRING "0.2.0"
#endif

namespace {
    juce::String meterLabel(int beatsPerBar) {
        return beatsPerBar == 3 ? "Signature: 3/4" : "Signature: 4/4";
    }

    juce::String axisLabel(bool bars) {
        return bars ? "Time axis: Bars" : "Time axis: Secs";
    }
}

MainComponent::MainComponent() {
    gridOriginMs = juce::Time::getMillisecondCounterHiRes();
    addAndMakeVisible(uiRoot);

    juce::FileChooser::registerCustomMimeTypeForFileExtension("application/json", "drumsess");
    juce::FileChooser::registerCustomMimeTypeForFileExtension("application/json", "drumpat");
    juce::FileChooser::registerCustomMimeTypeForFileExtension("application/json", "drumkit");

    auto& lookAndFeel = juce::LookAndFeel::getDefaultLookAndFeel();
    lookAndFeel.setColour(juce::Label::textColourId, textColour);
    lookAndFeel.setColour(juce::TextButton::buttonColourId, controlBackgroundColour);
    lookAndFeel.setColour(juce::TextButton::buttonOnColourId, accentColour);
    lookAndFeel.setColour(juce::TextButton::textColourOffId, textColour);
    lookAndFeel.setColour(juce::TextButton::textColourOnId, textColour);
    lookAndFeel.setColour(juce::ComboBox::outlineColourId, borderColour);
    lookAndFeel.setColour(juce::Slider::textBoxTextColourId, textColour);
    lookAndFeel.setColour(juce::Slider::textBoxOutlineColourId, borderColour);
    lookAndFeel.setColour(juce::TextEditor::textColourId, textColour);
    lookAndFeel.setColour(juce::TextEditor::outlineColourId, borderColour);
    lookAndFeel.setColour(juce::TextEditor::focusedOutlineColourId, accentColour);
    lookAndFeel.setColour(juce::PopupMenu::textColourId, textColour);
    lookAndFeel.setColour(juce::PopupMenu::headerTextColourId, accentColour);
    lookAndFeel.setColour(juce::PopupMenu::backgroundColourId, panelBackgroundColour);

    const auto savedSession = settings.getValue("lastReadSessionFile", "");

    if (savedSession.isNotEmpty())
        lastReadSessionFile = drumkick::libraryFileFromReference(savedSession);

    const double savedBpm = juce::jlimit(40.0, 240.0, settings.getDoubleValue("bpm", 120.0));
    const int savedMeter = settings.getIntValue("meter", drumkick::beatsPerBar) == 3 ? 3 : drumkick::beatsPerBar;
    barsMode = settings.getBoolValue("bars", true);
    gridQuantum = drumkick::normalizePatternGridQuantum(
        settings.getIntValue("gridQuantum", drumkick::defaultPatternGridQuantum));
    const double savedZoom = drumkick::clampVisibleMs(settings.getDoubleValue("zoom", drumkick::defaultVisibleMs));
    lastSavedZoom = savedZoom;
    audioTrimMs = juce::jlimit(-100.0, 300.0, settings.getDoubleValue("audioTrimMs", 0.0));
    midiInputDelayMs = juce::jlimit(0.0, 100.0, settings.getDoubleValue("midiInputDelayMs", 0.0));
    const auto savedMetronomeMode = drumkick::normalizeMetronomeMode(
        settings.getIntValue("metronomeMode", 0));

    if (settings.containsKey("kit")) {
        std::vector<drumkick::KitDrum> loadedKit;

        if (drumkick::parseKit(settings.getValue("kit", "").toStdString(), loadedKit))
            kit = drumkick::sanitizeKit(loadedKit);
        else
            kit = drumkick::defaultKit();
    }
    else {
        kit = drumkick::defaultKit();
    }

    // Persist the normalized kit so saved and runtime mappings stay in sync.
    const auto kitText = juce::String(drumkick::serializeKit(kit));

    if (settings.getValue("kit", "") != kitText) {
        settings.setValue("kit", kitText);
        settings.saveIfNeeded();
    }

    bpmLabel.setText("BPM", juce::dontSendNotification);
    bpmLabel.setJustificationType(juce::Justification::centred);
    bpmLabel.setInterceptsMouseClicks(false, false);
    uiRoot.addAndMakeVisible(bpmLabel);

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
    bpmSlider.setColour(juce::Slider::backgroundColourId, borderColour);
    bpmSlider.setColour(juce::Slider::trackColourId, juce::Colour(0xff4db8ff));
    bpmSlider.setColour(juce::Slider::thumbColourId, juce::Colour(0xff4db8ff));
    bpmSlider.setColour(juce::Slider::textBoxTextColourId, textColour);
    bpmSlider.setColour(juce::Slider::textBoxOutlineColourId, borderColour);
    bpmSlider.setLookAndFeel(&bpmSliderLookAndFeel);
    uiRoot.addAndMakeVisible(bpmSlider);
    bpmLabel.toFront(false);

    const auto configureOffsetSlider = [](juce::Slider& slider, double minimum, double maximum,
                                           double value) {
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 22);
        slider.setRange(minimum, maximum, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
        slider.setValue(value, juce::dontSendNotification);
        slider.setColour(juce::Slider::backgroundColourId, borderColour);
        slider.setColour(juce::Slider::trackColourId, juce::Colour(0xff4db8ff));
        slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xff4db8ff));
        slider.setColour(juce::Slider::textBoxTextColourId, textColour);
        slider.setColour(juce::Slider::textBoxOutlineColourId, borderColour);
    };
    configureOffsetSlider(audioTrimSlider, -100.0, 300.0, audioTrimMs);
    configureOffsetSlider(midiDelaySlider, 0.0, 100.0, midiInputDelayMs);
    audioTrimSlider.onValueChange = [this] {
        audioTrimMs = audioTrimSlider.getValue();
        settings.setValue("audioTrimMs", audioTrimMs);
    };
    audioTrimSlider.onDragEnd = [this] { settings.saveIfNeeded(); };
    midiDelaySlider.onValueChange = [this] {
        midiInputDelayMs = midiDelaySlider.getValue();
        settings.setValue("midiInputDelayMs", midiInputDelayMs);
    };
    midiDelaySlider.onDragEnd = [this] { settings.saveIfNeeded(); };
    metroButton.onClick = [this] { cycleMetronomeMode(); };
    uiRoot.addAndMakeVisible(metroButton);
    setMetronomeMode(savedMetronomeMode);

    startButton.setButtonText("Start");
    stylePrimaryButton(startButton);
    startButton.onClick = [this] {
        graph.setStopped(! graph.isStopped());
    };
    uiRoot.addAndMakeVisible(startButton);

    graph.onStoppedChanged = [this](bool stoppedNow) { handleStoppedChanged(stoppedNow); };

    metro.beatsPerBar.store(savedMeter, std::memory_order_relaxed);
    meterButton.setButtonText(meterLabel(savedMeter));
    meterButton.onClick = [this] {
        const int newMeter = metro.beatsPerBar.load(std::memory_order_relaxed) == 4 ? 3 : 4;
        metro.beatsPerBar.store(newMeter, std::memory_order_relaxed);
        meterButton.setButtonText(meterLabel(newMeter));
        settings.setValue("meter", newMeter);
        settings.saveIfNeeded();
        uiRoot.repaint(beatArea);
        updateGraphGrid();
        if (graph.isStopped())
            graph.repaint();
    };

    axisButton.setButtonText(axisLabel(barsMode));
    axisButton.onClick = [this] {
        barsMode = ! barsMode;
        axisButton.setButtonText(axisLabel(barsMode));
        settings.setValue("bars", barsMode);
        settings.saveIfNeeded();
        updateGraphGrid();
        graph.repaint();
    };

    resetButton.setButtonText("Factory Reset");
    styleDangerButton(resetButton);
    resetButton.onClick = [this] {
        juce::Component::SafePointer<MainComponent> safeThis(this);
        juce::AlertWindow::showOkCancelBox(
            juce::MessageBoxIconType::QuestionIcon,
            "Factory Reset",
            "Reset all settings to defaults?",
            "OK", "Cancel", &uiRoot,
            juce::ModalCallbackFunction::create([safeThis](int result) {
                if (safeThis != nullptr && result != 0)
                    safeThis->resetSettings();
            }));
    };

    hamburgerButton.onClick = [this] {
        if (patternEditor.isVisible() || kitEditor.isVisible())
            return;

        optionsDialog.open(uiRoot);
    };
    uiRoot.addAndMakeVisible(hamburgerButton);
    uiRoot.addChildComponent(optionsDialog);

    saveButton.setButtonText("Save");
    stylePrimaryButton(saveButton);
    saveButton.onClick = [this] {
        sessionDialog.close();
        saveSession();
    };

    saveAsButton.setButtonText("Save As");
    saveAsButton.onClick = [this] {
        sessionDialog.close();
        chooseSaveAsSession();
    };

    loadButton.setButtonText("Load");
    loadButton.onClick = [this] {
        sessionDialog.close();
        chooseLoadSessionFile();
    };

    clearButton.setButtonText("Clear");
    styleDangerButton(clearButton);
    clearButton.onClick = [this] {
        sessionDialog.close();
        graph.clearSession();
        loadedSessionFileName.clear();
        currentSessionFile = {};
        lastReadSessionFile = {};
        settings.removeValue("lastReadSessionFile");
        settings.saveIfNeeded();
        resetSimulation();
        updateWindowTitle();
        updateFilesLabel();
        uiRoot.repaint(beatArea);
        updateStartButton();
    };

    sessionButton.setButtonText("Session");
    sessionButton.onClick = [this] { sessionDialog.open(uiRoot); };
    uiRoot.addAndMakeVisible(sessionButton);
    uiRoot.addChildComponent(sessionDialog);

    exitButton.setButtonText("Exit");
    exitButton.onClick = [] {
        if (auto* app = juce::JUCEApplication::getInstance())
            app->systemRequestedQuit();
    };
    uiRoot.addAndMakeVisible(exitButton);

    patternButton.setButtonText("Pattern");
    patternButton.onClick = [this] { showPatternEditor(true); };
    uiRoot.addAndMakeVisible(patternButton);

    gridButton.setButtonText(patternGridButtonLabel(gridQuantum));
    gridButton.onClick = [this] {
        showPatternGridMenu(gridButton, gridQuantum, [this](int quantum) {
            applyPatternGridQuantum(quantum);
        });
    };

    kitButton.setButtonText("Kit");
    kitButton.onClick = [this] { showKitEditor(true); };
    uiRoot.addAndMakeVisible(kitButton);

    simButton.setButtonText("SIM");
    simButton.setClickingTogglesState(true);
    simButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2e4a6b));
    simButton.onClick = [this] { resetSimulation(); };
    uiRoot.addAndMakeVisible(simButton);

    patternEditor.setGridQuantum(gridQuantum);
    patternEditor.onDone = [this] { showPatternEditor(false); };
    patternEditor.onHitsChanged = [this] { updatePatternSteps(); };
    patternEditor.onGridQuantumChanged = [this](int quantum) {
        applyPatternGridQuantum(quantum);
    };
    patternEditor.onPatternLoaded = [this] {
        if (graph.isStopped())
            graph.fitStoppedViewToContent();
    };
    uiRoot.addChildComponent(patternEditor);

    kitEditor.onDone = [this] { showKitEditor(false); };
    kitEditor.onKitChanged = [this](const std::vector<drumkick::KitDrum>& newKit) {
        applyKit(newKit);
    };
    uiRoot.addChildComponent(kitEditor);

    statusLabel.setFont(juce::FontOptions(12.0f));
    statusLabel.setColour(juce::Label::textColourId, textColour);
    statusLabel.setJustificationType(juce::Justification::centredLeft);
    uiRoot.addAndMakeVisible(statusLabel);

    sessionLabel.setFont(juce::FontOptions(12.0f));
    sessionLabel.setColour(juce::Label::textColourId, mutedTextColour);
    sessionLabel.setJustificationType(juce::Justification::centredLeft);
    uiRoot.addAndMakeVisible(sessionLabel);

    patternLabel.setFont(juce::FontOptions(12.0f));
    patternLabel.setColour(juce::Label::textColourId, mutedTextColour);
    patternLabel.setJustificationType(juce::Justification::centredLeft);
    uiRoot.addAndMakeVisible(patternLabel);

    timingLabel.setFont(juce::FontOptions(12.0f));
    timingLabel.setColour(juce::Label::textColourId, mutedTextColour);
    timingLabel.setJustificationType(juce::Justification::centredLeft);
    timingLabel.setText("Metronome timing: stopped", juce::dontSendNotification);
    uiRoot.addAndMakeVisible(timingLabel);

    folderLabel.setFont(juce::FontOptions(11.0f));
    folderLabel.setColour(juce::Label::textColourId, mutedTextColour);
    folderLabel.setJustificationType(juce::Justification::centredLeft);
    folderLabel.setMinimumHorizontalScale(0.8f);
    folderButton.setButtonText("Change Files Folder...");
    folderButton.onClick = [this] {
        optionsDialog.close();
        chooseLibraryDirectory(! drumkick::hasStoredLibrary(settings));
    };
    updateLibraryLabel();

    uiRoot.addAndMakeVisible(graph);
    graph.setVisibleMs(savedZoom);
    graph.setKit(kit);
    patternEditor.setKit(drumkick::enabledKit(kit));
    updatePatternSteps();
    kitEditor.setKit(kit);
    graph.onTimeOriginChanged = [this](double newOrigin) {
        gridOriginMs = newOrigin;
        updateGraphGrid();

        if (graph.isStopped())
            graph.repaint();
    };

    brandLabel.setText("DrumKick", juce::dontSendNotification);
    brandLabel.setFont(juce::Font(juce::FontOptions(16.0f)).boldened());
    brandLabel.setColour(juce::Label::textColourId, textColour);
    brandLabel.setJustificationType(juce::Justification::centredLeft);
    brandLabel.setInterceptsMouseClicks(false, false);
    uiRoot.addAndMakeVisible(brandLogo);
    uiRoot.addAndMakeVisible(brandLabel);

    versionLabel.setText("v" JUCE_APPLICATION_VERSION_STRING, juce::dontSendNotification);
    versionLabel.setFont(juce::FontOptions(11.0f));
    versionLabel.setColour(juce::Label::textColourId, mutedTextColour);
    versionLabel.setJustificationType(juce::Justification::centredRight);
    versionLabel.setInterceptsMouseClicks(false, false);
    uiRoot.addAndMakeVisible(versionLabel);

   #if JUCE_ANDROID
    midiStatusText = getAndroidMidiStatus();
   #else
    midiStatusText = "No MIDI input - connect drumkit";
   #endif
    updateStatusLabel();

    updateFilesLabel();

    // Push the initial grid before the first timer tick so the first paint
    // doesn't show bar numbers relative to a zero origin.
    updateGraphGrid();
    patternEditor.loadPreviousPattern();
    updatePatternSteps();
    updateFilesLabel();
    graph.fitStoppedViewToContent();
    setSize(1100, 620);
    startTimerHz(60);

    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::Timer::callAfterDelay(50, [safeThis] {
        if (safeThis != nullptr)
            safeThis->startAudioAndMidi();
    });
    juce::Timer::callAfterDelay(100, [safeThis] {
        if (safeThis != nullptr)
            safeThis->initialiseLibrary();
    });
}

MainComponent::~MainComponent() {
    stopTimer();
    bpmSlider.setLookAndFeel(nullptr);
    settings.saveIfNeeded();
    for (auto& open : midiInputs)
        open.input->stop();
    midiInputs.clear();
    shutdownAudio();
}

void MainComponent::paint(juce::Graphics& g) {
    g.fillAll(appBackgroundColour);
}

bool MainComponent::keyPressed(const juce::KeyPress& key) {
    if (juce::Component::getCurrentlyModalComponent() != nullptr)
        return false;

    TimelineGraphComponent* target = nullptr;

    if (patternEditor.isVisible())
        target = &patternEditor;
    else if (! kitEditor.isVisible() && graph.isVisible())
        target = &graph;

    if (target == nullptr)
        return false;

    const auto mods = key.getModifiers();
    const bool ctrlCmd = mods.isCtrlDown() || mods.isCommandDown();
    const int keyCode = key.getKeyCode();
    const auto text = key.getTextCharacter();
    const bool plus = keyCode == '+' || keyCode == '=' || text == '+'
                      || text == '=' || keyCode == juce::KeyPress::numberPadAdd;
    const bool minus = keyCode == '-' || text == '-'
                       || keyCode == juce::KeyPress::numberPadSubtract;
    const bool zero = keyCode == '0' || text == '0'
                      || keyCode == juce::KeyPress::numberPad0;

    if (plus) {
        target->zoomIn();
        return true;
    }

    if (minus) {
        target->zoomOut();
        return true;
    }

    if (ctrlCmd && zero) {
        target->resetZoom();
        return true;
    }

    return false;
}

void MainComponent::UiRoot::paint(juce::Graphics& g) {
    owner.paintUi(g);
}

void MainComponent::UiRoot::resized() {
    owner.layoutUi();
}

void MainComponent::paintUi(juce::Graphics& g) {
    g.fillAll(appBackgroundColour);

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

juce::BorderSize<int> MainComponent::currentSafeAreaInsets() const {
   #if JUCE_ANDROID
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto* display = displays.getDisplayForRect(getScreenBounds());

    if (display == nullptr)
        display = displays.getPrimaryDisplay();

    if (display != nullptr)
        return display->safeAreaInsets;
   #endif

    return {};
}

void MainComponent::resized() {
    const auto fullBounds = getLocalBounds();
    appliedSafeAreaInsets = currentSafeAreaInsets();
    const auto bounds = appliedSafeAreaInsets.subtractedFrom(fullBounds);
    const float targetScale = juce::jlimit(0.7f, 2.0f,
        juce::jmin(static_cast<float>(bounds.getWidth()) / 1100.0f,
                   static_cast<float>(bounds.getHeight()) / 620.0f));
    const int logicalWidth = juce::jmax(1, juce::roundToInt(bounds.getWidth() / targetScale));
    const int logicalHeight = juce::jmax(1, juce::roundToInt(bounds.getHeight() / targetScale));
    const float scale = juce::jmin(static_cast<float>(bounds.getWidth()) / static_cast<float>(logicalWidth),
                                   static_cast<float>(bounds.getHeight()) / static_cast<float>(logicalHeight));
    const float offsetX = static_cast<float>(bounds.getX())
                        + (static_cast<float>(bounds.getWidth()) - logicalWidth * scale) * 0.5f;
    const float offsetY = static_cast<float>(bounds.getY())
                        + (static_cast<float>(bounds.getHeight()) - logicalHeight * scale) * 0.5f;

    uiRoot.setTransform(juce::AffineTransform());
    uiRoot.setBounds(0, 0, logicalWidth, logicalHeight);
    uiRoot.setTransform(juce::AffineTransform::scale(scale).translated(offsetX, offsetY));
}

void MainComponent::layoutUi() {
    const auto bounds = uiRoot.getLocalBounds();
    auto area = bounds.reduced(12);

    auto top = area.removeFromTop(48);
    // Reserve the hamburger first so it always stays at the far right.
    hamburgerButton.setBounds(top.removeFromRight(42).reduced(0, 4));
    top.removeFromRight(8);
    // 788px covers brand + version + all fixed-width controls other than the slider.
    const int sliderWidth = juce::jlimit(120, 272, top.getWidth() - 788);

    brandLogo.setBounds(top.removeFromLeft(28).withSizeKeepingCentre(28, 28));
    top.removeFromLeft(8);
    brandLabel.setBounds(top.removeFromLeft(76).reduced(0, 4));
    top.removeFromLeft(8);
    versionLabel.setBounds(top.removeFromLeft(42));
    top.removeFromLeft(12);

    auto sliderArea = top.removeFromLeft(sliderWidth);
    bpmSlider.setBounds(sliderArea.reduced(0, 4));
    const auto sliderBounds = bpmSlider.getBounds();
    bpmLabel.setBounds(sliderBounds.getRight() - 64 - BpmSliderLookAndFeel::labelGap + 2,
                       sliderBounds.getY(), BpmSliderLookAndFeel::labelGap - 6,
                       sliderBounds.getHeight());

    top.removeFromLeft(8);
    metroButton.setBounds(top.removeFromLeft(80).reduced(0, 4));
    top.removeFromLeft(8);
    beatArea = top.removeFromLeft(100);
    top.removeFromLeft(8);
    startButton.setBounds(top.removeFromLeft(72).reduced(0, 4));
    top.removeFromLeft(8);
    sessionButton.setBounds(top.removeFromLeft(76).reduced(0, 4));
    top.removeFromLeft(8);
    patternButton.setBounds(top.removeFromLeft(76).reduced(0, 4));
    top.removeFromLeft(8);
    kitButton.setBounds(top.removeFromLeft(50).reduced(0, 4));
    top.removeFromLeft(8);
    simButton.setBounds(top.removeFromLeft(46).reduced(0, 4));
    top.removeFromLeft(8);
    exitButton.setBounds(top.removeFromRight(50).reduced(0, 4));

    auto info = area.removeFromTop(24);
    const int columnGap = 16;
    const int columnWidth = juce::jmax(80, (info.getWidth() - 3 * columnGap) / 4);
    auto column = [&info, columnGap, columnWidth](juce::Label& label, bool gap) {
        label.setBounds(info.removeFromLeft(columnWidth));
        if (gap)
            info.removeFromLeft(columnGap);
    };
    column(statusLabel, true);
    column(sessionLabel, true);
    column(patternLabel, true);
    column(timingLabel, false);

    area.removeFromTop(4);
    graph.setBounds(area);
    patternEditor.setBounds(bounds);
    kitEditor.setBounds(bounds);
    optionsDialog.setBounds(bounds);
    sessionDialog.setBounds(bounds);
}

void MainComponent::resetSettings() {
    bpmSlider.setValue(120.0);
    metro.beatsPerBar.store(drumkick::beatsPerBar, std::memory_order_relaxed);
    meterButton.setButtonText(meterLabel(drumkick::beatsPerBar));
    barsMode = true;
    axisButton.setButtonText(axisLabel(true));
    gridQuantum = drumkick::defaultPatternGridQuantum;
    gridButton.setButtonText(patternGridButtonLabel(gridQuantum));
    patternEditor.setGridQuantum(gridQuantum);
    setMetronomeMode(drumkick::MetronomeMode::Off);
    graph.setVisibleMs(drumkick::defaultVisibleMs);
    lastSavedZoom = drumkick::defaultVisibleMs;
    audioTrimMs = 0.0;
    midiInputDelayMs = 0.0;
    audioTrimSlider.setValue(0.0, juce::dontSendNotification);
    midiDelaySlider.setValue(0.0, juce::dontSendNotification);
    applyKit(drumkick::defaultKit());

    settings.setValue("bpm", 120.0);
    settings.setValue("meter", drumkick::beatsPerBar);
    settings.setValue("bars", true);
    settings.setValue("gridQuantum", gridQuantum);
    settings.setValue("zoom", drumkick::defaultVisibleMs);
    settings.setValue("audioTrimMs", 0.0);
    settings.setValue("midiInputDelayMs", 0.0);
    settings.saveIfNeeded();

   #if JUCE_ANDROID
    clearAndroidSavedMidiDevice();
   #endif

    updateGraphGrid();
    uiRoot.repaint(beatArea);
    graph.repaint();
}

void MainComponent::updateLibraryLabel() {
   #if JUCE_ANDROID
    const auto name = drumkick::storedLibraryDisplayName(settings);
    folderLabel.setText(name.isNotEmpty() ? name + "  (only this folder is accessible)"
                                          : "No folder selected",
                        juce::dontSendNotification);
   #else
    folderLabel.setText(drumkick::storedLibraryDisplayName(settings), juce::dontSendNotification);
   #endif
}

void MainComponent::initialiseLibrary() {
    updateLibraryLabel();

    if (! drumkick::hasStoredLibrary(settings)) {
        showFirstUseLibraryDialog();
        return;
    }

    const auto reference = drumkick::storedLibraryReference(settings);
    juce::String displayName;

    if (! drumkick::prepareLibraryReference(reference, false, &displayName)) {
       #if JUCE_ANDROID
        drumkick::clearStoredLibrary(settings);
        updateLibraryLabel();
        juce::Component::SafePointer<MainComponent> safeThis(this);
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::WarningIcon, "Folder Access Needed",
            "DrumKick can no longer access its selected folder. Please choose it again.",
            "OK", &uiRoot);
        showFirstUseLibraryDialog();
       #else
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::WarningIcon, "Folder Error",
            "Could not use \n" + reference, "OK", &uiRoot);
       #endif
    }
    else if (displayName != drumkick::storedLibraryDisplayName(settings)
             && drumkick::storedLibraryReference(settings) == reference) {
        settings.setValue("libraryTreeName", displayName);
        settings.saveIfNeeded();
        updateLibraryLabel();
    }
}

void MainComponent::showFirstUseLibraryDialog() {
   #if JUCE_ANDROID
    chooseLibraryDirectory(true);
   #else
    const auto defaultDir = drumkick::defaultLibraryDirectory();
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::QuestionIcon,
        "DrumKick Files Folder",
        "Choose where DrumKick stores sessions, patterns and kits.\nDefault: "
            + defaultDir.getFullPathName(),
        "Choose Folder...", "Use Default", &uiRoot,
        juce::ModalCallbackFunction::create([safeThis, defaultDir](int result) {
            if (safeThis == nullptr)
                return;

            if (result != 0)
                safeThis->chooseLibraryDirectory(true);
            else {
                const auto path = defaultDir.getFullPathName();
                safeThis->applyLibraryReference(path, path, true);
            }
        }));
   #endif
}

void MainComponent::chooseLibraryDirectory(bool copySamples) {
   #if JUCE_ANDROID
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::QuestionIcon,
        "DrumKick Files Folder",
        "Android will ask you to select a folder for DrumKick. DrumKick can only access the folder you select, for example Documents/DrumKit. Inside it, DrumKick creates Sessions, Patterns and Kits.",
        "Choose Folder...", "Cancel", &uiRoot,
        juce::ModalCallbackFunction::create([safeThis, copySamples](int result) {
            if (safeThis != nullptr && result != 0)
                safeThis->launchLibraryDirectoryChooser(copySamples);
        }));
   #else
    launchLibraryDirectoryChooser(copySamples);
   #endif
}

void MainComponent::launchLibraryDirectoryChooser(bool copySamples) {
    juce::Component::SafePointer<MainComponent> safeThis(this);
    drumkick::chooseLibraryFolder(
        settings, &uiRoot, sessionFileChooser,
        [safeThis, copySamples](const juce::String& reference) {
            if (safeThis == nullptr)
                return;

            if (reference.isEmpty()) {
               #if ! JUCE_ANDROID
                if (copySamples) {
                    const auto defaultDir = drumkick::defaultLibraryDirectory();
                    const auto path = defaultDir.getFullPathName();
                    safeThis->applyLibraryReference(path, path, true);
                }
               #endif
                return;
            }

            juce::String displayName;

            if (! drumkick::prepareLibraryReference(reference, copySamples, &displayName)) {
                drumkick::releaseLibraryReference(reference);
                juce::AlertWindow::showMessageBoxAsync(
                    juce::MessageBoxIconType::WarningIcon, "Folder Error",
                    "Could not create or write to the selected folder.", "OK",
                    safeThis.getComponent());
                return;
            }

            safeThis->applyLibraryReference(reference, displayName, false);
        });
}

void MainComponent::applyLibraryReference(const juce::String& reference,
                                          const juce::String& displayName, bool copySamples) {
    if (! drumkick::prepareLibraryReference(reference, copySamples)) {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Folder Error",
                                               "Could not create or write to the selected folder.",
                                               "OK", &uiRoot);
        return;
    }

    juce::String actualName = displayName;

    if (actualName.isEmpty())
        drumkick::prepareLibraryReference(reference, false, &actualName);

    drumkick::storeLibraryReference(settings, reference, actualName);
    updateLibraryLabel();
}

void MainComponent::saveSession() {
    if (! currentSessionFile.isValid()) {
        chooseSaveAsSession();
        return;
    }

    saveSessionToFile(currentSessionFile);
}

void MainComponent::saveSessionToFile(const drumkick::LibraryFile& file) {
    const auto json = graph.serializeSession(static_cast<double>(bpmSlider.getValue()),
                                             metro.beatsPerBar.load(std::memory_order_relaxed),
                                             barsMode);

    if (! drumkick::writeLibraryFile(file, json)) {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Save failed",
                                               "Could not write " + file.name,
                                               "OK", this);
        return;
    }

    currentSessionFile = file;
    loadedSessionFileName = file.name;
    updateWindowTitle();
    updateFilesLabel();
}

void MainComponent::chooseSaveAsSession() {
    const auto name = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".drumsess";
    juce::Component::SafePointer<MainComponent> safeThis(this);
    drumkick::chooseLibraryFile(
        settings, "Sessions", true, name, ".drumsess", &uiRoot, sessionFileChooser,
        [safeThis](drumkick::LibraryFile file) {
            if (safeThis == nullptr || ! file.isValid())
                return;

            safeThis->saveSessionToFile(file);
        });
}

void MainComponent::chooseLoadSessionFile() {
    juce::Component::SafePointer<MainComponent> safeThis(this);
    drumkick::chooseLibraryFile(
        settings, "Sessions", false, {}, ".drumsess", &uiRoot, sessionFileChooser,
        [safeThis](drumkick::LibraryFile file) {
            if (safeThis == nullptr || ! drumkick::libraryFileExists(file))
                return;

            safeThis->loadSessionFile(file);
        });
}

void MainComponent::loadSessionFile(const drumkick::LibraryFile& file) {
    juce::String text;

    if (! drumkick::readLibraryFile(file, text)) {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Load failed",
                                               "Could not read " + file.name,
                                               "OK", this);
        return;
    }

    double loadedBpm = 120.0;
    int loadedMeter = 4;
    bool loadedBars = true;

    // Sessions are loaded in the stopped state; HitGraph re-anchors the take's
    // end to the current view edge using the stored relative times.
    if (! graph.isStopped())
        graph.setStopped(true);

    if (! graph.loadSession(text, loadedBpm, loadedMeter, loadedBars)) {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Load failed",
                                               "Could not read " + file.name,
                                               "OK", this);
        return;
    }

    bpmSlider.setValue(juce::jlimit(40.0, 240.0, loadedBpm));
    metro.beatsPerBar.store(loadedMeter == 3 ? 3 : 4, std::memory_order_relaxed);
    meterButton.setButtonText(meterLabel(loadedMeter));
    barsMode = loadedBars;
    axisButton.setButtonText(axisLabel(barsMode));

    settings.setValue("bpm", bpmSlider.getValue());
    settings.setValue("meter", metro.beatsPerBar.load(std::memory_order_relaxed));
    settings.setValue("bars", barsMode);
    settings.saveIfNeeded();

    currentSessionFile = file;
    lastReadSessionFile = file;
    settings.setValue("lastReadSessionFile", file.reference);
    settings.saveIfNeeded();
    loadedSessionFileName = file.name;
    updateWindowTitle();
    updateFilesLabel();
    updateGraphGrid();
    uiRoot.repaint(beatArea);
    graph.repaint();
    updateStartButton();
}

void MainComponent::updateWindowTitle() {
    juce::String title = "DrumKick";

    if (loadedSessionFileName.isNotEmpty())
        title += " - " + loadedSessionFileName;

    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        window->setName(title);
}

void MainComponent::updateFilesLabel() {
    const auto sessionName = loadedSessionFileName.isNotEmpty()
                                 ? loadedSessionFileName
                                 : juce::String("none");
    const auto sessionText = "Session: " + sessionName;
    const auto patternText = "Pattern: " + patternEditor.getStatusName();

    if (sessionLabel.getText() != sessionText)
        sessionLabel.setText(sessionText, juce::dontSendNotification);

    if (patternLabel.getText() != patternText)
        patternLabel.setText(patternText, juce::dontSendNotification);
}

void MainComponent::updateStatusLabel() {
    juce::String text = midiStatusText;
    juce::StringArray warnings;

    if (! reportedLatencyKnown)
        warnings.add("Audio latency unknown");

    if (audioIsBluetooth)
        warnings.add("Bluetooth audio: latency variable");

    if (midiStatusText.containsIgnoreCase("bluetooth"))
        warnings.add("Bluetooth MIDI: latency variable");

    if (! warnings.isEmpty())
        text += " | " + warnings.joinIntoString(" | ");

    if (statusLabel.getText() != text)
        statusLabel.setText(text, juce::dontSendNotification);
}

void MainComponent::updateGraphGrid() {
    const double bpm = juce::jlimit(20.0, 400.0, static_cast<double>(bpmSlider.getValue()));
    const double beatMs = 60000.0 / bpm;
    const int beatCount = metro.beatsPerBar.load(std::memory_order_relaxed);
    graph.setGrid(gridOriginMs, beatMs, beatCount, barsMode, gridQuantum);
    patternEditor.setGrid(beatMs, beatCount);
}

void MainComponent::applyPatternGridQuantum(int newQuantum) {
    newQuantum = drumkick::normalizePatternGridQuantum(newQuantum);

    if (gridQuantum == newQuantum)
        return;

    gridQuantum = newQuantum;
    gridButton.setButtonText(patternGridButtonLabel(gridQuantum));
    settings.setValue("gridQuantum", gridQuantum);
    settings.saveIfNeeded();
    patternEditor.setGridQuantum(gridQuantum);
    updateGraphGrid();
    graph.repaint();
}

void MainComponent::setMainControlsVisible(bool visible) {
    brandLogo.setVisible(visible);
    brandLabel.setVisible(visible);
    versionLabel.setVisible(visible);
    bpmLabel.setVisible(visible);
    bpmSlider.setVisible(visible);
    metroButton.setVisible(visible);
    startButton.setVisible(visible);
    hamburgerButton.setVisible(visible);
    sessionButton.setVisible(visible);
    patternButton.setVisible(visible);
    kitButton.setVisible(visible);
    simButton.setVisible(visible);
    exitButton.setVisible(visible);
    statusLabel.setVisible(visible);
    sessionLabel.setVisible(visible);
    patternLabel.setVisible(visible);
    timingLabel.setVisible(visible);
    graph.setVisible(visible);
}

void MainComponent::resetLiveTiming() {
    const juce::SpinLock::ScopedLockType lock(timingLock);
    timing.reset();
    liveUsedPatternEvents.clear();
    liveUsedPatternEventTimes.clear();
}

void MainComponent::updatePatternSteps() {
    // Pattern hits are kept when a drum is disabled/removed so they reappear if
    // it is re-enabled, but only hits for currently enabled kit notes should
    // drive the metronome clicks and graph overlay.
    const auto enabled = drumkick::enabledKit(kit);
    auto activeHits = patternEditor.getHits();
    activeHits.erase(std::remove_if(activeHits.begin(), activeHits.end(),
                                    [&enabled](const drumkick::PatternHit& hit) {
                                        return std::none_of(enabled.begin(), enabled.end(),
                                                            [&hit](const drumkick::KitDrum& drum) {
                                                                return drum.note == hit.note;
                                                            });
                                    }),
                     activeHits.end());
    activePatternHits = activeHits;
    resetLiveTiming();
    const auto clicks = drumkick::buildPatternClicks(activeHits);

    for (size_t i = 0; i < clicks.words.size(); ++i)
        metro.patternClickWords[i].store(clicks.words[i], std::memory_order_relaxed);

    metro.patternMaxStep.store(clicks.maxStep, std::memory_order_relaxed);
    graph.setPatternOverlay(activeHits);
}

void MainComponent::showPatternEditor(bool shouldShow) {
    // Pattern and Kit editors are full-window non-modal overlays; only one is
    // shown at a time, and the main controls behind them are hidden.
    if (shouldShow && optionsDialog.isVisible())
        optionsDialog.close();

    if (shouldShow && sessionDialog.isVisible())
        sessionDialog.close();

    kitEditor.cancelLearning();
    kitEditor.setVisible(false);
    patternEditor.setKit(drumkick::enabledKit(kit));
    patternEditor.setBounds(uiRoot.getLocalBounds());
    patternEditor.setVisible(shouldShow);
    updatePatternSteps();
    setMainControlsVisible(! shouldShow);

    if (shouldShow)
        patternEditor.toFront(true);
}

void MainComponent::showKitEditor(bool shouldShow) {
    if (shouldShow && optionsDialog.isVisible())
        optionsDialog.close();

    if (shouldShow && sessionDialog.isVisible())
        sessionDialog.close();

    patternEditor.setVisible(false);
    kitEditor.setKit(kit);
    kitEditor.setBounds(uiRoot.getLocalBounds());
    kitEditor.setVisible(shouldShow);
    setMainControlsVisible(! shouldShow);

    if (shouldShow)
        kitEditor.toFront(true);
    else
        kitEditor.cancelLearning();
}

bool MainComponent::closeOpenEditors() {
    if (! patternEditor.isVisible() && ! kitEditor.isVisible())
        return false;

    showPatternEditor(false);
    showKitEditor(false);
    return true;
}
