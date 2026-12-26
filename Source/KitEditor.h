// Kit editor overlay declaration: drum list, MIDI learn and kit file I/O.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "DrumLogic.h"
#include "SettingsStore.h"

class KitEditor : public juce::Component {
public:
    explicit KitEditor(SettingsStore& settingsToUse);
    ~KitEditor() override;

    std::function<void(const std::vector<drumkick::KitDrum>&)> onKitChanged;
    std::function<void()> onDone;

    void setKit(const std::vector<drumkick::KitDrum>& newKit);
    bool isLearning() const;
    void cancelLearning();
    bool handleMidiNote(int note);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    static constexpr int rowHeight = 40;

    struct KitList : public juce::Component {
        explicit KitList(KitEditor& ownerToUse);

        void resized() override;
        void cancelNoteEdit();
        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent& e) override;
        void mouseDrag(const juce::MouseEvent& e) override;
        void mouseUp(const juce::MouseEvent& e) override;

    private:
        void beginNoteEdit(int row, const juce::Rectangle<int>& noteArea);
        void positionNoteEditor();
        void commitNoteEdit();
        juce::Rectangle<int> rowBounds(int row) const;
        int rowAt(float y) const;
        int rowAtClamped(float y) const;
        void layoutRow(int row, juce::Rectangle<int>& tick, juce::Rectangle<int>& handle,
                       juce::Rectangle<int>& name, juce::Rectangle<int>& note,
                       juce::Rectangle<int>& learn, juce::Rectangle<int>& del) const;

        KitEditor& owner;
        juce::TextEditor noteEditor;
        int editingRow = -1;
        int draggingIndex = -1;
        int dragStartIndex = -1;
    };

    void updateListSize();
    void setStatus(const juce::String& text);
    void commit(std::vector<drumkick::KitDrum> next);
    void commitCurrentKit();
    void toggleEnabled(int row);
    void toggleLearn(int row);
    void deleteDrum(int row);
    void showAddMenu();
    void addDrum(int catalogIndex);
    bool useNativeFileChooser() const;
    juce::File defaultKitDirectory() const;
    juce::File rememberedDirectory() const;
    void rememberDirectoryOf(const juce::File& file);
    juce::String serializeKitFile() const;
    bool loadKitFile(const juce::String& json);
    void chooseSaveFile();
    void chooseLoadFile();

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
