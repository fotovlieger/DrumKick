// KitList row rendering, note editing and drag-reorder interaction.
#include "KitEditor.h"

#include <cmath>

KitEditor::KitList::KitList(KitEditor& ownerToUse) : owner(ownerToUse) {
    noteEditor.setFont(juce::FontOptions(13.0f));
    noteEditor.setJustification(juce::Justification::centred);
    noteEditor.setInputRestrictions(3, "0123456789");
    noteEditor.setIndents(2, 0);
    noteEditor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff181c23));
    noteEditor.setColour(juce::TextEditor::textColourId, juce::Colour(0xffffffff));
    noteEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff4b5362));
    noteEditor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff6fb6ff));
    noteEditor.setColour(juce::TextEditor::highlightColourId, juce::Colour(0xff2e4a6b));
    noteEditor.onReturnKey = [this] { commitNoteEdit(); };
    noteEditor.onEscapeKey = [this] { cancelNoteEdit(); };
    // commitNoteEdit()/cancelNoteEdit() clear editingRow before dropping focus,
    // so the re-entrant onFocusLost call becomes a no-op.
    noteEditor.onFocusLost = [this] { commitNoteEdit(); };
    addChildComponent(noteEditor);
}

void KitEditor::KitList::resized() {
    if (editingRow >= 0)
        positionNoteEditor();
}

void KitEditor::KitList::cancelNoteEdit() {
    if (editingRow < 0)
        return;

    editingRow = -1;
    noteEditor.giveAwayKeyboardFocus();
    noteEditor.setVisible(false);
    owner.grabKeyboardFocus();

    if (auto* peer = owner.getPeer())
        peer->refreshTextInputTarget();

    repaint();
}

void KitEditor::KitList::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff15171c));

    if (owner.kit.empty()) {
        g.setColour(juce::Colour(0xff6b7382));
        g.setFont(15.0f);
        g.drawText("No drums in kit. Press + to add one.",
                   8, 12, juce::jmax(0, getWidth() - 16), 36,
                   juce::Justification::centred);
        return;
    }

    for (int row = 0; row < static_cast<int>(owner.kit.size()); ++row) {
        juce::Rectangle<int> tick, handle, name, note, learn, del;
        layoutRow(row, tick, handle, name, note, learn, del);

        const bool enabled = owner.kit[static_cast<size_t>(row)].enabled;
        const bool learning = row == owner.learnIndex;
        const bool dragging = row == draggingIndex;
        const auto rowArea = rowBounds(row).reduced(6, 2).toFloat();
        auto background = learning ? juce::Colour(0xff24384f) : juce::Colour(0xff20242c);

        if (! enabled)
            background = background.darker(0.25f);

        if (dragging)
            background = background.brighter(0.12f);

        g.setColour(background);
        g.fillRoundedRectangle(rowArea, 6.0f);
        g.setColour(learning ? juce::Colour(0xff6fb6ff)
                             : (dragging ? juce::Colour(0xff8b93a3) : juce::Colour(0xff30363d)));
        g.drawRoundedRectangle(rowArea, 6.0f, 1.0f);

        auto tickBox = tick.withSizeKeepingCentre(18, 18).toFloat();
        g.setColour(enabled ? juce::Colour(0xff2e4a6b) : juce::Colour(0xff252a33));
        g.fillRoundedRectangle(tickBox, 4.0f);
        g.setColour(enabled ? juce::Colour(0xff6fb6ff) : juce::Colour(0xff4b5362));
        g.drawRoundedRectangle(tickBox, 4.0f, 1.2f);

        if (enabled) {
            juce::Path check;
            check.startNewSubPath(tickBox.getX() + 3.6f, tickBox.getCentreY());
            check.lineTo(tickBox.getX() + 7.4f, tickBox.getBottom() - 4.4f);
            check.lineTo(tickBox.getRight() - 3.2f, tickBox.getY() + 4.2f);
            g.setColour(juce::Colour(0xffffffff));
            g.strokePath(check, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
        }

        const float cx = static_cast<float>(handle.getCentreX());
        const float cy = static_cast<float>(handle.getCentreY());
        g.setColour(enabled ? juce::Colour(0xff8b93a3) : juce::Colour(0xff555d6b));

        for (const int dy : { -5, 0, 5 })
            g.drawLine(cx - 5.0f, cy + static_cast<float>(dy),
                       cx + 5.0f, cy + static_cast<float>(dy), 1.5f);

        g.setColour(enabled ? juce::Colour(0xffe6eaf0) : juce::Colour(0xff6f7785));
        g.setFont(14.0f);
        g.drawText(drumkick::kitDrumName(owner.kit[static_cast<size_t>(row)]),
                   name, juce::Justification::centredLeft, true);

        const auto noteArea = note.toFloat();
        g.setColour(juce::Colour(0xff181c23));
        g.fillRoundedRectangle(noteArea, 4.0f);
        g.setColour(juce::Colour(0xff353c4a));
        g.drawRoundedRectangle(noteArea, 4.0f, 1.0f);
        g.setColour(enabled ? juce::Colour(0xffb8c0cc) : juce::Colour(0xff626a78));
        g.setFont(12.0f);
        g.drawText("Note " + juce::String(owner.kit[static_cast<size_t>(row)].note),
                   note, juce::Justification::centred, false);

        const auto learnArea = learn.toFloat();
        g.setColour(learning ? juce::Colour(0xff2e4a6b) : juce::Colour(0xff2b303a));
        g.fillRoundedRectangle(learnArea, 5.0f);
        g.setColour(learning ? juce::Colour(0xff6fb6ff) : juce::Colour(0xff454d5c));
        g.drawRoundedRectangle(learnArea, 5.0f, 1.0f);
        g.setColour(learning ? juce::Colour(0xffffffff)
                             : (enabled ? juce::Colour(0xffd4dae4) : juce::Colour(0xff7a8290)));
        g.setFont(12.0f);
        g.drawText(learning ? "Press pad..." : "Learn", learn,
                   juce::Justification::centred, false);

        const auto deleteArea = del.toFloat();
        g.setColour(juce::Colour(0xff34272b));
        g.fillRoundedRectangle(deleteArea, 5.0f);
        g.setColour(juce::Colour(0xff5d3a42));
        g.drawRoundedRectangle(deleteArea, 5.0f, 1.0f);
        g.setColour(enabled ? juce::Colour(0xffffb3b3) : juce::Colour(0xff9c747c));
        g.setFont(15.0f);
        g.drawText(juce::String::fromUTF8("\xc3\x97"), del,
                   juce::Justification::centred, false);
    }
}

void KitEditor::KitList::mouseDown(const juce::MouseEvent& e) {
    commitNoteEdit();
    setViewportIgnoreDragFlag(false);
    draggingIndex = -1;
    dragStartIndex = -1;

    const int row = rowAt(e.position.y);

    if (row < 0 || row >= static_cast<int>(owner.kit.size()))
        return;

    juce::Rectangle<int> tick, handle, name, note, learn, del;
    layoutRow(row, tick, handle, name, note, learn, del);
    const auto point = e.position.toInt();

    if (tick.contains(point)) {
        owner.toggleEnabled(row);
        return;
    }

    if (note.contains(point)) {
        owner.cancelLearning();
        beginNoteEdit(row, note);
        return;
    }

    if (learn.contains(point)) {
        owner.toggleLearn(row);
        return;
    }

    if (del.contains(point)) {
        owner.deleteDrum(row);
        return;
    }

    if (handle.contains(point)) {
        owner.cancelLearning();
        draggingIndex = row;
        dragStartIndex = row;
        setViewportIgnoreDragFlag(true);
        repaint();
    }
}

void KitEditor::KitList::mouseDrag(const juce::MouseEvent& e) {
    if (draggingIndex < 0 || owner.kit.empty())
        return;

    const int target = rowAtClamped(e.position.y);

    if (target >= 0 && target != draggingIndex) {
        // Mutate the shown kit directly for live reorder feedback; the owner only
        // persists/propagates the change once on mouseUp().
        drumkick::moveKitDrum(owner.kit, draggingIndex, target);
        draggingIndex = target;
        repaint();
    }
}

void KitEditor::KitList::mouseUp(const juce::MouseEvent& e) {
    juce::ignoreUnused(e);

    if (draggingIndex < 0)
        return;

    const bool reordered = draggingIndex != dragStartIndex;
    draggingIndex = -1;
    dragStartIndex = -1;
    setViewportIgnoreDragFlag(false);

    if (reordered)
        owner.commitCurrentKit();
    else
        repaint();
}

void KitEditor::KitList::beginNoteEdit(int row, const juce::Rectangle<int>& noteArea) {
    editingRow = row;
    noteEditor.setText(juce::String(owner.kit[static_cast<size_t>(row)].note), false);
    noteEditor.setBounds(noteArea);
    noteEditor.setVisible(true);
    noteEditor.toFront(false);
    noteEditor.grabKeyboardFocus();
    noteEditor.selectAll();
    owner.setStatus("Enter a MIDI note (0-127) and press Enter.");
    repaint();
}

void KitEditor::KitList::positionNoteEditor() {
    if (editingRow < 0 || editingRow >= static_cast<int>(owner.kit.size()))
        return;

    juce::Rectangle<int> tick, handle, name, note, learn, del;
    layoutRow(editingRow, tick, handle, name, note, learn, del);
    noteEditor.setBounds(note);
}

void KitEditor::KitList::commitNoteEdit() {
    if (editingRow < 0)
        return;

    const int row = editingRow;
    const auto text = noteEditor.getText().trim();
    editingRow = -1;
    noteEditor.giveAwayKeyboardFocus();
    noteEditor.setVisible(false);
    owner.grabKeyboardFocus();

    if (auto* peer = owner.getPeer())
        peer->refreshTextInputTarget();

    if (row < 0 || row >= static_cast<int>(owner.kit.size())) {
        repaint();
        return;
    }

    if (text.isEmpty() || ! text.containsOnly("0123456789")) {
        owner.setStatus("Note must be a number from 0 to 127.");
        repaint();
        return;
    }

    const int note = text.getIntValue();

    if (note < 0 || note > 127) {
        owner.setStatus("Note must be a number from 0 to 127.");
        repaint();
        return;
    }

    if (drumkick::kitHasNote(owner.kit, note, row)) {
        owner.setStatus("Note " + juce::String(note) + " is already assigned to another drum.");
        repaint();
        return;
    }

    const auto currentName = juce::String(
        drumkick::kitDrumName(owner.kit[static_cast<size_t>(row)]));

    if (owner.kit[static_cast<size_t>(row)].note == note) {
        owner.setStatus(currentName + " note remains " + juce::String(note) + ".");
        repaint();
        return;
    }

    auto next = owner.kit;
    next[static_cast<size_t>(row)].note = note;
    const auto name = juce::String(drumkick::kitDrumName(next[static_cast<size_t>(row)]));
    owner.commit(std::move(next));
    owner.setStatus(name + " note set to " + juce::String(note) + ".");
}

juce::Rectangle<int> KitEditor::KitList::rowBounds(int row) const {
    return { 0, 4 + row * rowHeight, getWidth(), rowHeight };
}

int KitEditor::KitList::rowAt(float y) const {
    const int row = static_cast<int>(std::floor((y - 4.0f) / static_cast<float>(rowHeight)));

    if (row < 0 || row >= static_cast<int>(owner.kit.size()))
        return -1;

    return row;
}

int KitEditor::KitList::rowAtClamped(float y) const {
    if (owner.kit.empty())
        return -1;

    // Clamp to the last row so dragging past the bottom still reorders to the end.
    const int row = static_cast<int>(std::floor((y - 4.0f) / static_cast<float>(rowHeight)));
    return juce::jlimit(0, static_cast<int>(owner.kit.size()) - 1, row);
}

void KitEditor::KitList::layoutRow(int row, juce::Rectangle<int>& tick, juce::Rectangle<int>& handle,
               juce::Rectangle<int>& name, juce::Rectangle<int>& note,
               juce::Rectangle<int>& learn, juce::Rectangle<int>& del) const {
    auto inner = rowBounds(row).reduced(10, 3);
    tick = inner.removeFromLeft(28);
    handle = inner.removeFromLeft(24);
    inner.removeFromLeft(4);
    del = inner.removeFromRight(34).reduced(0, 4);
    inner.removeFromRight(6);
    learn = inner.removeFromRight(88).reduced(0, 4);
    inner.removeFromRight(10);
    note = inner.removeFromRight(78);
    inner.removeFromRight(6);
    name = inner;
}
