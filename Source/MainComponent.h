// Main application component declaration: controls, graph, MIDI and audio.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <memory>
#include <vector>

#include "DrumLogic.h"
#include "FileLibrary.h"
#include "HitGraph.h"
#include "KitEditor.h"
#include "MidiBridge.h"
#include "PatternEditor.h"
#include "SettingsStore.h"
#include "UiComponents.h"

#ifndef JUCE_APPLICATION_VERSION_STRING
#define JUCE_APPLICATION_VERSION_STRING "0.2.3"
#endif

struct MetroState {
    // Shared between the message thread (UI/metrics) and the audio thread.
    // Pattern clicks are mirrored from PatternEditor as a bitset so the audio
    // callback never has to touch UI-owned vectors.
    MetroState() {
        for (auto& word : patternClickWords)
            word.store(0, std::memory_order_relaxed);
    }

    std::atomic<float> bpm { 120.0f };
    std::atomic<bool> running { false };
    std::atomic<int> beat { -1 };
    std::atomic<double> lastBeatMs { 0.0 };
    std::atomic<double> beatPeriodMs { 500.0 };
    std::atomic<double> outputLatencyMs { 0.0 };
    std::atomic<double> runStartMs { 0.0 };
    std::atomic<int> beatsPerBar { drumkick::beatsPerBar };
    std::atomic<int> mode { static_cast<int>(drumkick::MetronomeMode::Off) };
    std::array<std::atomic<std::uint64_t>, drumkick::patternClickWordCount> patternClickWords;
    std::atomic<int> patternMaxStep { -1 };
};

class MainComponent : public juce::AudioAppComponent,
                      public juce::MidiInputCallback,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    class UiRoot : public juce::Component {
    public:
        explicit UiRoot(MainComponent& ownerToUse) : owner(ownerToUse) {}
        void paint(juce::Graphics& g) override;
        void resized() override;

    private:
        MainComponent& owner;
    };

    void prepareToPlay(int, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override;

    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override;
    bool closeOpenEditors();

private:
    struct OpenMidiInput {
        juce::String identifier;
        juce::String name;
        std::unique_ptr<juce::MidiInput> input;
    };

    void drainPendingMidiHits();
    void handleIncomingNote(int note, double hitMs);
    void applyKit(std::vector<drumkick::KitDrum> newKit);
    void recordHit(int note, double hitMs);
    void resetClick();
    void updateStartButton();
    void setMetronomeRunning(bool shouldRun);
    void setMetronomeMode(drumkick::MetronomeMode mode);
    void cycleMetronomeMode();
    void updatePatternSteps();
    void resetLiveTiming();
    void resetSimulation();
    bool loadSimulationNotes();
    void tickSimulation(double nowMs);
    void handleStoppedChanged(bool stoppedNow);
    void refreshMidiInputs();
    void timerCallback() override;
    juce::BorderSize<int> currentSafeAreaInsets() const;
    void resetSettings();
    void initialiseLibrary();
    void showFirstUseLibraryDialog();
    void chooseLibraryDirectory(bool copySamples);
    void launchLibraryDirectoryChooser(bool copySamples);
    void applyLibraryReference(const juce::String& reference, const juce::String& displayName,
                               bool copySamples);
    void updateLibraryLabel();
    void saveSession();
    void saveSessionToFile(const drumkick::LibraryFile& file);
    void chooseSaveAsSession();
    void chooseLoadSessionFile();
    void loadSessionFile(const drumkick::LibraryFile& file);
    void updateGraphGrid();
    void applyPatternGridQuantum(int newQuantum);
    void updateWindowTitle();
    void updateFilesLabel();
    void updateStatusLabel();
    void setMainControlsVisible(bool visible);
    void showEditorOverlay(juce::Component& editor, bool shouldShow);
    void showPatternEditor(bool shouldShow);
    void showKitEditor(bool shouldShow);
    void paintUi(juce::Graphics& g);
    void layoutUi();
    void startAudioAndMidi();

    SettingsStore settings;
    HitGraph graph;
    BpmSliderLookAndFeel bpmSliderLookAndFeel;
    BrandLogo brandLogo;
    juce::Label brandLabel;
    juce::Label versionLabel;
    juce::Label bpmLabel;
    juce::Slider bpmSlider;
    MetronomeButton metroButton;
    HamburgerButton hamburgerButton;
    juce::TextButton startButton;
    juce::TextButton meterButton;
    juce::TextButton axisButton;
    juce::TextButton resetButton;
    juce::TextButton gridButton;
    juce::TextButton folderButton;
    juce::Label folderLabel;
    juce::Slider audioTrimSlider;
    juce::Slider midiDelaySlider;
    OptionsDialog optionsDialog { meterButton, axisButton, resetButton, gridButton,
                                  folderButton, folderLabel, audioTrimSlider, midiDelaySlider };
    juce::TextButton saveButton;
    juce::TextButton saveAsButton;
    juce::TextButton loadButton;
    juce::TextButton clearButton;
    SessionDialog sessionDialog { saveButton, saveAsButton, loadButton, clearButton };
    juce::TextButton sessionButton;
    juce::TextButton patternButton;
    juce::TextButton kitButton;
    juce::TextButton simButton;
    juce::TextButton exitButton;
    PatternEditor patternEditor { settings };
    KitEditor kitEditor { settings };
    juce::Label statusLabel;
    juce::Label sessionLabel;
    juce::Label patternLabel;
    juce::Label timingLabel;
    juce::Rectangle<int> beatArea;
    int midiRefreshCountdown = 30;
    bool startupStarted = false;
    int zoomSaveCountdown = 0;

    double gridOriginMs = 0.0;
    double lastRunStartSeen = 0.0;
    double lastGridOutputLatencyMs = -1.0;
    double audioTrimMs = 0.0;
    double midiInputDelayMs = 0.0;
    double lastSavedZoom = drumkick::defaultVisibleMs;
    juce::String midiStatusText;
    bool reportedLatencyKnown = false;
    bool audioIsBluetooth = false;
    std::vector<drumkick::KitDrum> kit;
    std::vector<drumkick::PatternHit> activePatternHits;
    std::vector<drumkick::PatternEventKey> liveUsedPatternEvents;
    std::vector<double> liveUsedPatternEventTimes;
    std::vector<drumkick::MidiHit> simNotes;
    size_t simNextNoteIndex = 0;
    double simAnchorMs = 0.0;
    bool simPrepared = false;
    bool simAnchorAtRunStart = false;
    bool barsMode = true;
    int gridQuantum = drumkick::defaultPatternGridQuantum;
    juce::String loadedSessionFileName;
    drumkick::LibraryFile currentSessionFile;
    drumkick::LibraryFile lastReadSessionFile;
    std::unique_ptr<juce::FileChooser> sessionFileChooser;

    MetroState metro;
    std::atomic<bool> restartFlag { true };
    drumkick::BeatScheduler scheduler;
    drumkick::StepScheduler stepScheduler;

    juce::SpinLock timingLock;
    drumkick::TimingStats timing;

    // Click oscillator state lives only on the audio thread (reset in prepareToPlay).
    float clickPhase = 0.0f;
    float clickFreq = 1100.0f;
    int clickSamplesLeft = 0;
    int clickSamplesTotal = 1;

    std::vector<OpenMidiInput> midiInputs;
    juce::BorderSize<int> appliedSafeAreaInsets;
    UiRoot uiRoot { *this };
};
