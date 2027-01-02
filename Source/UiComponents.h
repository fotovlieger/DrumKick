// Shared UI widgets, drum colour mapping and graph geometry helpers.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <vector>

#include "DrumLogic.h"

inline const juce::Colour accentColour(0xffffc857);
inline const juce::Colour textColour(0xffd8dee9);
inline const juce::Colour mutedTextColour(0xff9aa6b8);
inline const juce::Colour borderColour(0xff3a4352);
inline const juce::Colour dangerColour(0xffff6b6b);
inline const juce::Colour appBackgroundColour(0xff1e232b);
inline const juce::Colour panelBackgroundColour(0xff242a34);
inline const juce::Colour controlBackgroundColour(0xff2c3440);
inline const juce::Colour graphBackgroundColour(0xff1b1f27);

inline juce::Colour noteColour(int note) {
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

inline juce::String patternGridButtonLabel(int quantum) {
    return juce::String("Grid: ") + drumkick::patternGridLabel(quantum);
}

inline void showPatternGridMenu(juce::Component& target, int currentQuantum,
                                std::function<void(int)> onSelected) {
    juce::PopupMenu menu;

    for (size_t i = 0; i < drumkick::patternGridChoices.size(); ++i) {
        const auto& choice = drumkick::patternGridChoices[i];
        menu.addItem(static_cast<int>(i) + 1, juce::String(choice.label), true,
                     choice.quantum == currentQuantum);
    }

    juce::Component::SafePointer<juce::Component> safeTarget(&target);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&target),
                       [safeTarget, onSelected](int result) {
                           if (safeTarget == nullptr || result <= 0
                               || result > static_cast<int>(drumkick::patternGridChoices.size()))
                               return;

                           onSelected(drumkick::patternGridChoices[
                               static_cast<size_t>(result - 1)].quantum);
                       });
}

inline void stylePrimaryButton(juce::TextButton& button) {
    button.setColour(juce::TextButton::buttonColourId, accentColour);
    button.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff1a1d23));
    button.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff1a1d23));
    button.setColour(juce::ComboBox::outlineColourId, accentColour);
}

inline void styleDangerButton(juce::TextButton& button) {
    button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2226));
    button.setColour(juce::TextButton::textColourOffId, dangerColour);
    button.setColour(juce::TextButton::textColourOnId, dangerColour);
    button.setColour(juce::ComboBox::outlineColourId, dangerColour.withAlpha(0.55f));
}

class BrandLogo : public juce::Component {
public:
    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat();
        const float w = b.getWidth();
        const float u = w / 512.0f;
        const auto xAt = [&](float x) { return b.getX() + x * u; };
        const auto yAt = [&](float y) { return b.getY() + y * u; };

        g.setColour(juce::Colour(0xff15171c));
        g.fillRoundedRectangle(b, w * 0.225f);

        const auto disc = [&](float r, juce::Colour c) {
            g.setColour(c);
            g.fillEllipse(xAt(256.0f - r), yAt(256.0f - r), 2.0f * r * u, 2.0f * r * u);
        };
        disc(150.0f, juce::Colour(0xffff4d4d));
        disc(120.0f, juce::Colour(0xff101217));
        disc(112.0f, juce::Colour(0xffff9e2e));
        disc(82.0f, juce::Colour(0xff101217));
        disc(74.0f, juce::Colour(0xffffe04d));
        disc(42.0f, juce::Colour(0xff101217));
        disc(34.0f, juce::Colour(0xffff4d4d));

        const float c = 0.70710678f;
        const auto p = [&](float lx, float ly) {
            return juce::Point<float>(xAt(256.0f + (lx * c + ly * c) * 1.0f),
                                      yAt(256.0f + (-lx * c + ly * c) * 1.0f));
        };
        const auto addPoly = [&](juce::Path& path, std::initializer_list<juce::Point<float>> pts) {
            auto it = pts.begin();
            path.startNewSubPath(it->x, it->y);
            for (++it; it != pts.end(); ++it)
                path.lineTo(it->x, it->y);
            path.closeSubPath();
        };

        const float s = 14.0f;
        const float fh = 30.0f;
        const auto tail = p(-218.0f, 0.0f);
        const auto shaftEnd = p(-72.0f, 0.0f);
        g.setColour(juce::Colour(0xff101217));
        g.drawLine(tail.x, tail.y, shaftEnd.x, shaftEnd.y, juce::jmax(2.2f, 30.0f * u));
        g.setColour(accentColour);
        g.drawLine(tail.x, tail.y, shaftEnd.x, shaftEnd.y, juce::jmax(1.2f, 16.0f * u));

        juce::Path head;
        addPoly(head, { p(8.0f, 0.0f), p(-104.0f, 38.0f), p(-84.0f, 0.0f), p(-104.0f, -38.0f) });
        g.setColour(juce::Colour(0xff101217));
        g.strokePath(head, juce::PathStrokeType(juce::jmax(1.6f, 14.0f * u)));
        g.setColour(accentColour);
        g.fillPath(head);

        g.setColour(juce::Colour(0xff4db8ff));
        for (int i = 0; i < 3; ++i) {
            const float xc = -210.0f + static_cast<float>(i) * 34.0f;
            const float bw = 22.0f;
            const float skew = 18.0f;
            juce::Path fin;
            addPoly(fin, { p(xc, -s), p(xc - skew, -s - fh),
                           p(xc - skew + bw, -s - fh), p(xc + bw, -s) });
            addPoly(fin, { p(xc, s), p(xc - skew, s + fh),
                           p(xc - skew + bw, s + fh), p(xc + bw, s) });
            g.fillPath(fin);
        }
    }
};

class BpmSliderLookAndFeel : public juce::LookAndFeel_V4 {
public:
    static constexpr int labelGap = 46;

    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override {
        auto layout = juce::LookAndFeel_V4::getSliderLayout(slider);
        if (layout.sliderBounds.getWidth() > labelGap + 20)
            layout.sliderBounds.setRight(layout.sliderBounds.getRight() - labelGap);
        return layout;
    }
};

class MetronomeButton : public juce::Button {
public:
    MetronomeButton() : juce::Button("Metronome") {}

    void setModeLabel(const juce::String& text) {
        if (modeLabel == text)
            return;

        modeLabel = text;
        repaint();
    }

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                     bool shouldDrawButtonAsDown) override {
        const auto bounds = getLocalBounds().toFloat();
        getLookAndFeel().drawButtonBackground(g, *this,
                                              findColour(juce::TextButton::buttonColourId),
                                              shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

        const float iconWidth = bounds.getWidth() * 0.30f;
        const float cx = bounds.getX() + iconWidth * 0.62f;
        const float cy = bounds.getCentreY();
        const float bodyW = juce::jmin(iconWidth * 0.85f, bounds.getHeight() * 0.45f);
        const float bodyH = bounds.getHeight() * 0.58f;
        g.setColour(textColour);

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

        if (modeLabel.isNotEmpty()) {
            g.setColour(textColour);
            g.setFont(juce::FontOptions(juce::jmin(16.0f, bounds.getHeight() * 0.6f)));
            g.drawText(modeLabel, bounds.getX() + iconWidth, bounds.getY(),
                       bounds.getWidth() - iconWidth, bounds.getHeight(),
                       juce::Justification::centred);
        }
    }

private:
    juce::String modeLabel;
};

class HamburgerButton : public juce::Button {
public:
    HamburgerButton() : juce::Button("Options") {}

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                     bool shouldDrawButtonAsDown) override {
        getLookAndFeel().drawButtonBackground(g, *this,
                                              findColour(juce::TextButton::buttonColourId),
                                              shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

        const auto bounds = getLocalBounds().toFloat();
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float halfW = juce::jmin(bounds.getWidth() * 0.30f, 9.0f);
        const float gap = juce::jmax(3.0f, bounds.getHeight() * 0.14f);
        g.setColour(textColour);

        for (int i = -1; i <= 1; ++i) {
            const float y = cy + static_cast<float>(i) * gap;
            g.drawLine(cx - halfW, y, cx + halfW, y, 1.8f);
        }
    }
};

// Modal overlay that re-parents and lays out the main component's existing
// meter/axis/reset buttons, so changes apply to the live UI underneath.
// The buttons stay owned by MainComponent; ~Component only detaches children.
class OptionsDialog : public juce::Component {
public:
    OptionsDialog(juce::TextButton& meter, juce::TextButton& axis, juce::TextButton& reset,
                  juce::TextButton& grid, juce::TextButton& folder, juce::Label& folderPath,
                  juce::Slider& audioTrim, juce::Slider& midiDelay)
        : meterButton(meter), axisButton(axis), resetButton(reset), gridButton(grid),
          folderButton(folder), folderLabel(folderPath),
          audioTrimSlider(audioTrim), midiDelaySlider(midiDelay) {
        addAndMakeVisible(meterButton);
        addAndMakeVisible(axisButton);
        addAndMakeVisible(gridButton);
        addAndMakeVisible(resetButton);
        addAndMakeVisible(folderButton);
        addAndMakeVisible(folderLabel);
        audioTrimLabel.setText("Audio trim", juce::dontSendNotification);
        midiDelayLabel.setText("MIDI delay", juce::dontSendNotification);
        for (auto* label : { &audioTrimLabel, &midiDelayLabel }) {
            label->setFont(juce::FontOptions(14.0f));
            label->setColour(juce::Label::textColourId, mutedTextColour);
            addAndMakeVisible(label);
        }
        addAndMakeVisible(audioTrimSlider);
        addAndMakeVisible(midiDelaySlider);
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
        g.setColour(panelBackgroundColour);
        g.fillRoundedRectangle(panel.toFloat(), 8.0f);
        g.setColour(borderColour);
        g.drawRoundedRectangle(panel.toFloat().reduced(0.5f), 8.0f, 1.0f);
        g.setColour(textColour);
        g.setFont(juce::Font(juce::FontOptions(17.0f)).boldened());
        g.drawText("Options", titleArea, juce::Justification::centredLeft);
        g.setColour(mutedTextColour);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText("Timing", sectionTiming, juce::Justification::centredLeft);
        g.drawText("Files", sectionFiles, juce::Justification::centredLeft);
        g.drawText("Audio & MIDI", sectionAudio, juce::Justification::centredLeft);
        g.drawText("Reset", sectionReset, juce::Justification::centredLeft);
        g.setColour(borderColour);
        g.drawHorizontalLine(dividerY1, static_cast<float>(panel.getX() + 18),
                             static_cast<float>(panel.getRight() - 18));
        g.drawHorizontalLine(dividerY2, static_cast<float>(panel.getX() + 18),
                             static_cast<float>(panel.getRight() - 18));
        g.drawHorizontalLine(dividerY3, static_cast<float>(panel.getX() + 18),
                             static_cast<float>(panel.getRight() - 18));
    }

    void resized() override {
        const int panelWidth = juce::jmin(juce::jmax(240, getWidth() - 40), 360);
        panel = getLocalBounds().withSizeKeepingCentre(panelWidth, 588);
        auto area = panel.reduced(18);
        titleArea = area.removeFromTop(28);
        area.removeFromTop(8);

        const auto place = [&area](juce::Component& component) {
            component.setBounds(area.removeFromTop(40).reduced(0, 2));
            area.removeFromTop(8);
        };
        const auto placeSlider = [&area](juce::Label& label, juce::Slider& slider) {
            auto row = area.removeFromTop(34);
            label.setBounds(row.removeFromLeft(96));
            slider.setBounds(row.reduced(0, 2));
            area.removeFromTop(4);
        };

        sectionTiming = area.removeFromTop(18);
        area.removeFromTop(4);
        place(meterButton);
        place(axisButton);
        place(gridButton);
        area.removeFromTop(2);
        dividerY1 = area.getY();
        area.removeFromTop(10);

        sectionFiles = area.removeFromTop(18);
        area.removeFromTop(4);
        folderLabel.setBounds(area.removeFromTop(22));
        area.removeFromTop(4);
        place(folderButton);
        area.removeFromTop(2);
        dividerY2 = area.getY();
        area.removeFromTop(10);

        sectionAudio = area.removeFromTop(18);
        area.removeFromTop(4);
        placeSlider(audioTrimLabel, audioTrimSlider);
        placeSlider(midiDelayLabel, midiDelaySlider);
        area.removeFromTop(2);
        dividerY3 = area.getY();
        area.removeFromTop(10);

        sectionReset = area.removeFromTop(18);
        area.removeFromTop(4);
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
    juce::TextButton& gridButton;
    juce::TextButton& folderButton;
    juce::Label& folderLabel;
    juce::Slider& audioTrimSlider;
    juce::Slider& midiDelaySlider;
    juce::Label audioTrimLabel;
    juce::Label midiDelayLabel;
    juce::TextButton closeButton;
    juce::Rectangle<int> panel;
    juce::Rectangle<int> titleArea;
    juce::Rectangle<int> sectionTiming;
    juce::Rectangle<int> sectionFiles;
    juce::Rectangle<int> sectionAudio;
    juce::Rectangle<int> sectionReset;
    int dividerY1 = 0;
    int dividerY2 = 0;
    int dividerY3 = 0;
};

class SessionDialog : public juce::Component {
public:
    SessionDialog(juce::TextButton& save, juce::TextButton& saveAs, juce::TextButton& load,
                  juce::TextButton& clear)
        : saveButton(save), saveAsButton(saveAs), loadButton(load), clearButton(clear) {
        addAndMakeVisible(saveButton);
        addAndMakeVisible(saveAsButton);
        addAndMakeVisible(loadButton);
        addAndMakeVisible(clearButton);
        closeButton.setButtonText("Close");
        closeButton.onClick = [this] { close(); };
        addAndMakeVisible(closeButton);
    }

    void open(juce::Component& owner) {
        setBounds(owner.getLocalBounds());
        setVisible(true);
        toFront(true);
        juce::Component::SafePointer<SessionDialog> safeThis(this);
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
        g.setColour(panelBackgroundColour);
        g.fillRoundedRectangle(panel.toFloat(), 8.0f);
        g.setColour(borderColour);
        g.drawRoundedRectangle(panel.toFloat().reduced(0.5f), 8.0f, 1.0f);
        g.setColour(textColour);
        g.setFont(juce::Font(juce::FontOptions(17.0f)).boldened());
        g.drawText("Session", titleArea, juce::Justification::centredLeft);
    }

    void resized() override {
        const int panelWidth = juce::jmin(juce::jmax(240, getWidth() - 40), 360);
        panel = getLocalBounds().withSizeKeepingCentre(panelWidth, 320);
        auto area = panel.reduced(18);
        titleArea = area.removeFromTop(28);
        area.removeFromTop(8);

        const auto place = [&area](juce::Component& component) {
            component.setBounds(area.removeFromTop(40).reduced(0, 2));
            area.removeFromTop(8);
        };

        place(loadButton);
        place(saveButton);
        place(saveAsButton);
        place(clearButton);
        place(closeButton);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (! panel.contains(e.getPosition()))
            close();
    }

private:
    juce::TextButton& saveButton;
    juce::TextButton& saveAsButton;
    juce::TextButton& loadButton;
    juce::TextButton& clearButton;
    juce::TextButton closeButton;
    juce::Rectangle<int> panel;
    juce::Rectangle<int> titleArea;
};


class LibraryFileDialog : public juce::Component, private juce::ListBoxModel {
public:
    LibraryFileDialog(juce::String dialogTitle, std::vector<juce::String> fileNames,
                      bool shouldSave, std::function<void(const juce::String&)> chosen,
                      std::function<void()> other, std::function<void()> dismissed)
        : title(std::move(dialogTitle)), files(std::move(fileNames)), saveMode(shouldSave),
          onChosen(std::move(chosen)), onOther(std::move(other)),
          onDismissed(std::move(dismissed)) {
        setWantsKeyboardFocus(true);
        listBox.setModel(this);
        listBox.setRowHeight(38);
        listBox.setMultipleSelectionEnabled(false);
        listBox.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        listBox.setColour(juce::ListBox::outlineColourId, borderColour);
        addAndMakeVisible(listBox);

        if (saveMode) {
            fileNameEditor.setFont(juce::FontOptions(14.0f));
            fileNameEditor.setColour(juce::TextEditor::backgroundColourId, controlBackgroundColour);
            fileNameEditor.setColour(juce::TextEditor::textColourId, textColour);
            fileNameEditor.setColour(juce::TextEditor::outlineColourId, borderColour);
            fileNameEditor.setColour(juce::TextEditor::focusedOutlineColourId, accentColour);
            fileNameEditor.setColour(juce::TextEditor::highlightColourId, accentColour.withAlpha(0.3f));
            fileNameEditor.setTextToShowWhenEmpty("File name", mutedTextColour);
            fileNameEditor.onReturnKey = [this] { finish(1); };
            addAndMakeVisible(fileNameEditor);
        }

        okButton.setButtonText(saveMode ? "Save" : "Open");
        stylePrimaryButton(okButton);
        okButton.onClick = [this] { finish(1); };
        addAndMakeVisible(okButton);

        otherButton.setButtonText("Other Location...");
        otherButton.onClick = [this] { finish(2); };
        addAndMakeVisible(otherButton);

        cancelButton.setButtonText("Cancel");
        cancelButton.onClick = [this] { finish(0); };
        addAndMakeVisible(cancelButton);

        if (! files.empty())
            listBox.selectRow(0);
    }

    ~LibraryFileDialog() override {
        listBox.setModel(nullptr);
    }

    void setInitialName(const juce::String& name) {
        if (saveMode) {
            fileNameEditor.setText(name, true);
            fileNameEditor.selectAll();
        }
    }

    void open(juce::Component& owner) {
        setBounds(owner.getLocalBounds());
        setVisible(true);
        toFront(true);
        juce::Component::SafePointer<LibraryFileDialog> safeThis(this);
        enterModalState(true,
                        juce::ModalCallbackFunction::create([safeThis](int) {
                            if (safeThis != nullptr) {
                                safeThis->setVisible(false);

                                if (safeThis->onDismissed)
                                    safeThis->onDismissed();
                            }
                        }),
                        false);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black.withAlpha(0.55f));
        g.setColour(panelBackgroundColour);
        g.fillRoundedRectangle(panel.toFloat(), 8.0f);
        g.setColour(borderColour);
        g.drawRoundedRectangle(panel.toFloat().reduced(0.5f), 8.0f, 1.0f);
        g.setColour(textColour);
        g.setFont(juce::Font(juce::FontOptions(17.0f)).boldened());
        g.drawText(title, titleArea, juce::Justification::centredLeft);
    }

    void resized() override {
        const int panelWidth = juce::jmin(juce::jmax(320, getWidth() - 40), 560);
        const int panelHeight = juce::jmin(juce::jmax(260, getHeight() - 40), 560);
        panel = getLocalBounds().withSizeKeepingCentre(panelWidth, panelHeight);
        auto area = panel.reduced(18);
        titleArea = area.removeFromTop(28);
        area.removeFromTop(8);

        auto bottom = area.removeFromBottom(saveMode ? 86 : 48);

        if (saveMode) {
            fileNameEditor.setBounds(bottom.removeFromTop(38));
            bottom.removeFromTop(8);
        }

        auto buttons = bottom.removeFromTop(40);
        cancelButton.setBounds(buttons.removeFromRight(90));
        buttons.removeFromRight(8);
        otherButton.setBounds(buttons.removeFromRight(156));
        buttons.removeFromRight(8);
        okButton.setBounds(buttons.removeFromRight(90));
        listBox.setBounds(area.reduced(0, 4));
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (! panel.contains(e.getPosition()))
            finish(0);
    }

private:
    int getNumRows() override {
        return static_cast<int>(files.size());
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                          bool rowIsSelected) override {
        if (row < 0 || row >= static_cast<int>(files.size()))
            return;

        const auto area = juce::Rectangle<int>(0, 0, width, height).reduced(2).toFloat();
        g.setColour(rowIsSelected ? accentColour.withAlpha(0.22f) : controlBackgroundColour);
        g.fillRoundedRectangle(area, 5.0f);
        g.setColour(rowIsSelected ? accentColour.withAlpha(0.55f) : borderColour);
        g.drawRoundedRectangle(area, 5.0f, 1.0f);
        g.setColour(textColour);
        g.setFont(juce::FontOptions(14.0f));
        g.drawText(files[static_cast<size_t>(row)],
                   juce::Rectangle<int>(0, 0, width, height).reduced(12, 0),
                   juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent&) override {
        if (saveMode && row >= 0 && row < static_cast<int>(files.size()))
            fileNameEditor.setText(files[static_cast<size_t>(row)], true);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
        if (row < 0 || row >= static_cast<int>(files.size()))
            return;

        listBox.selectRow(row);

        if (saveMode)
            fileNameEditor.setText(files[static_cast<size_t>(row)], true);

        finish(1);
    }

    void finish(int result) {
        if (finished)
            return;

        if (result == 1) {
            juce::String name;

            if (saveMode) {
                name = fileNameEditor.getText().trim();

                if (name.isEmpty() || name.containsAnyOf("/\\"))
                    return;
            }
            else {
                const int row = listBox.getSelectedRow();

                if (row < 0 || row >= static_cast<int>(files.size()))
                    return;

                name = files[static_cast<size_t>(row)];
            }

            finished = true;
            const auto callback = onChosen;
            close();

            if (callback)
                callback(name);
        }
        else if (result == 2) {
            finished = true;
            const auto callback = onOther;
            close();

            if (callback)
                callback();
        }
        else {
            finished = true;
            close();
        }
    }

    void close() {
        exitModalState(0);
        setVisible(false);
    }

    juce::String title;
    std::vector<juce::String> files;
    bool saveMode = false;
    bool finished = false;
    std::function<void(const juce::String&)> onChosen;
    std::function<void()> onOther;
    std::function<void()> onDismissed;
    juce::ListBox listBox;
    juce::TextEditor fileNameEditor;
    juce::TextButton okButton;
    juce::TextButton otherButton;
    juce::TextButton cancelButton;
    juce::Rectangle<int> panel;
    juce::Rectangle<int> titleArea;
};

inline float maxLaneHeightPx() {
    // Cap lane height at roughly 8mm scaled by the display's physical DPI so
    // lanes stay usable when there are only a few drums in the kit.
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
        const double dpi = display->dpi > 0.0 ? display->dpi : 96.0;
        const double scale = display->scale > 0.0 ? display->scale : 1.0;
        return static_cast<float>(8.0 * 0.7 * dpi / 25.4 / scale);
    }

    return 48.0f;
}

// Graph area inside a component: reserves a left gutter for drum-name labels
// and a bottom strip for the time axis / marker labels.
inline juce::Rectangle<float> graphGeometryFor(const juce::Rectangle<int>& graphBounds) {
    constexpr float labelWidth = 118.0f;
    constexpr float topPad = 12.0f;
    constexpr float bottomPad = 38.0f;

    const float x = static_cast<float>(graphBounds.getX()) + labelWidth + 8.0f;
    const float w = juce::jmax(10.0f, static_cast<float>(graphBounds.getWidth()) - labelWidth - 8.0f - 12.0f);
    const float h = juce::jmax(10.0f, static_cast<float>(graphBounds.getHeight()) - topPad - bottomPad);
    return { x, static_cast<float>(graphBounds.getY()) + topPad, w, h };
}

inline float graphRowHeightFor(float graphHeight, int laneCount) {
    if (laneCount <= 0)
        return 0.0f;

    return juce::jmin(graphHeight / static_cast<float>(laneCount), maxLaneHeightPx());
}

inline float graphAxisYFor(float graphTop, float graphH, float rowH, int laneCount) {
    if (laneCount <= 0)
        return graphTop + graphH;

    // Axis sits 16px below the last lane, clamped to the graph bounds.
    const float lanesBottom = graphTop + rowH * static_cast<float>(laneCount);
    return juce::jmin(lanesBottom + 16.0f, graphTop + graphH);
}
