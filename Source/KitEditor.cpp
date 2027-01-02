// KitEditor core logic, MIDI learn, kit menu and file load/save.
#include "KitEditor.h"

#include "UiComponents.h"

#include <algorithm>
#include <memory>

KitEditor::KitEditor(SettingsStore& settingsToUse)
    : settings(settingsToUse), list(*this) {
    setWantsKeyboardFocus(true);

    doneButton.setButtonText("Done");
    doneButton.onClick = [this] {
        if (onDone)
            onDone();
    };
    addAndMakeVisible(doneButton);

    saveButton.setButtonText("Save");
    stylePrimaryButton(saveButton);
    saveButton.onClick = [this] { chooseSaveFile(); };
    addAndMakeVisible(saveButton);

    loadButton.setButtonText("Load");
    loadButton.onClick = [this] { chooseLoadFile(); };
    addAndMakeVisible(loadButton);

    addButton.setButtonText("+");
    addButton.onClick = [this] { showAddMenu(); };
    addAndMakeVisible(addButton);

    statusLabel.setFont(juce::FontOptions(12.0f));
    statusLabel.setColour(juce::Label::textColourId, mutedTextColour);
    statusLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(statusLabel);

    viewport.setViewedComponent(&list, false);
    viewport.setScrollBarsShown(true, false);
    viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
    viewport.setScrollBarThickness(12);
    addAndMakeVisible(viewport);

    setStatus("Drag the handle to reorder. Use Learn, then hit a pad.");
}

KitEditor::~KitEditor() {
    viewport.setViewedComponent(nullptr, false);
}

void KitEditor::setKit(const std::vector<drumkick::KitDrum>& newKit) {
    kit = newKit;
    cancelLearning();
    list.cancelNoteEdit();
    updateListSize();
    list.repaint();
}

bool KitEditor::isLearning() const {
    return learningActive.load(std::memory_order_relaxed);
}

void KitEditor::cancelLearning() {
    learnIndex = -1;
    learningActive.store(false, std::memory_order_relaxed);
    list.repaint();
}

bool KitEditor::handleMidiNote(int note) {
    if (learnIndex < 0 || learnIndex >= static_cast<int>(kit.size()))
        return false;

    if (note < 0 || note >= 128)
        return true;

    // Duplicates are rejected but learning stays armed so the user can simply
    // hit another pad; commit() is what clears learn state on success.
    if (drumkick::kitHasNote(kit, note, learnIndex)) {
        setStatus("Note " + juce::String(note) + " is already assigned to another drum. Hit another pad.");
        return true;
    }

    auto next = kit;
    next[static_cast<size_t>(learnIndex)].note = note;
    const auto name = drumkick::kitDrumName(next[static_cast<size_t>(learnIndex)]);
    commit(std::move(next)); // commit() also clears the learn state.
    setStatus(juce::String(name) + " learned note " + juce::String(note) + ".");
    return true;
}

void KitEditor::paint(juce::Graphics& g) {
    g.fillAll(graphBackgroundColour);
    g.setColour(textColour);
    g.setFont(juce::Font(juce::FontOptions(17.0f)).boldened());
    g.drawText("Drum Kit", titleArea, juce::Justification::centredLeft);
    g.setColour(borderColour);
    g.drawHorizontalLine(47, 0.0f, static_cast<float>(getWidth()));
}

void KitEditor::resized() {
    auto area = getLocalBounds();
    auto top = area.removeFromTop(48).reduced(12, 0);

    doneButton.setBounds(top.removeFromRight(76).reduced(0, 8));
    top.removeFromRight(6);
    saveButton.setBounds(top.removeFromRight(64).reduced(0, 8));
    top.removeFromRight(6);
    loadButton.setBounds(top.removeFromRight(64).reduced(0, 8));
    top.removeFromRight(6);
    addButton.setBounds(top.removeFromRight(44).reduced(0, 8));
    titleArea = top.reduced(4, 0);

    statusLabel.setBounds(area.removeFromTop(24).reduced(16, 0));
    area.removeFromTop(4);
    viewport.setBounds(area.reduced(12, 0).withTrimmedBottom(8));
    updateListSize();
}

void KitEditor::updateListSize() {
    if (viewport.getWidth() <= 0)
        return;

    const int contentHeight = 8 + static_cast<int>(kit.size()) * rowHeight;
    const int height = juce::jmax(viewport.getHeight(), contentHeight);
    // Narrow the list by the scrollbar width when it is actually needed, so the
    // viewport doesn't show a horizontal scrollbar.
    const int scrollWidth = contentHeight > viewport.getHeight() ? viewport.getScrollBarThickness() : 0;
    list.setSize(juce::jmax(100, viewport.getWidth() - scrollWidth), height);
}

void KitEditor::setStatus(const juce::String& text) {
    statusLabel.setText(text, juce::dontSendNotification);
}

void KitEditor::commit(std::vector<drumkick::KitDrum> next) {
    cancelLearning();
    kit = std::move(next);
    updateListSize();
    list.repaint();

    if (onKitChanged)
        onKitChanged(kit);
}

void KitEditor::commitCurrentKit() {
    commit(kit);
}

void KitEditor::toggleEnabled(int row) {
    if (row < 0 || row >= static_cast<int>(kit.size()))
        return;

    auto next = kit;
    next[static_cast<size_t>(row)].enabled = ! next[static_cast<size_t>(row)].enabled;
    const bool enabled = next[static_cast<size_t>(row)].enabled;
    const auto name = drumkick::kitDrumName(next[static_cast<size_t>(row)]);
    commit(std::move(next));
    setStatus((enabled ? "Enabled " : "Disabled ") + juce::String(name) + ".");
}

void KitEditor::toggleLearn(int row) {
    if (row < 0 || row >= static_cast<int>(kit.size()))
        return;

    if (learnIndex == row) {
        cancelLearning();
        setStatus("Learn cancelled.");
        return;
    }

    cancelLearning();
    learnIndex = row;
    learningActive.store(true, std::memory_order_relaxed);
    setStatus("Learning " + juce::String(drumkick::kitDrumName(kit[static_cast<size_t>(row)]))
              + ": hit a pad...");
    list.repaint();
}

void KitEditor::deleteDrum(int row) {
    if (row < 0 || row >= static_cast<int>(kit.size()))
        return;

    const auto name = drumkick::kitDrumName(kit[static_cast<size_t>(row)]);
    auto next = kit;
    next.erase(next.begin() + row);
    commit(std::move(next));
    setStatus("Removed " + juce::String(name) + ".");
}

void KitEditor::showAddMenu() {
    juce::PopupMenu menu;
    // menu ids are 1-based; catalogIndexById[menuId] maps back to a catalog
    // index (-1 for headings/disabled entries). Index 0 is an unused sentinel.
    std::vector<int> catalogIndexById(1, -1);
    juce::String currentCategory;
    bool anyItem = false;
    int menuId = 1;
    const auto& catalog = drumkick::drumCatalog();

    for (int i = 0; i < static_cast<int>(catalog.size()); ++i) {
        const auto& definition = catalog[static_cast<size_t>(i)];

        if (drumkick::kitHasId(kit, definition.id))
            continue;

        if (currentCategory != definition.category) {
            currentCategory = definition.category;
            menu.addSectionHeader(currentCategory);
        }

        const bool noteInUse = drumkick::kitHasNote(kit, definition.defaultNote);
        auto text = juce::String(definition.name) + "  (note "
                    + juce::String(definition.defaultNote);

        if (noteInUse)
            text += ", in use";

        text += ")";
        menu.addItem(menuId, text, ! noteInUse, false);
        catalogIndexById.push_back(noteInUse ? -1 : i);
        ++menuId;
        anyItem = true;
    }

    if (! anyItem) {
        menu.addItem(menuId, "All common drums are already in the kit", false, false);
        catalogIndexById.push_back(-1);
    }

    juce::Component::SafePointer<KitEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addButton),
                       [safeThis, catalogIndexById](int result) {
                           if (safeThis == nullptr || result <= 0
                               || result >= static_cast<int>(catalogIndexById.size()))
                               return;

                           const int catalogIndex = catalogIndexById[static_cast<size_t>(result)];

                           if (catalogIndex >= 0)
                               safeThis->addDrum(catalogIndex);
                       });
}

void KitEditor::addDrum(int catalogIndex) {
    const auto& catalog = drumkick::drumCatalog();

    if (catalogIndex < 0 || catalogIndex >= static_cast<int>(catalog.size()))
        return;

    const auto& definition = catalog[static_cast<size_t>(catalogIndex)];

    if (drumkick::kitHasId(kit, definition.id)
        || drumkick::kitHasNote(kit, definition.defaultNote))
        return;

    auto next = kit;
    next.push_back({ definition.id, definition.defaultNote });
    const auto name = juce::String(definition.name);
    const int note = definition.defaultNote;
    commit(std::move(next));
    setStatus("Added " + name + " (note " + juce::String(note) + ").");
}

bool KitEditor::useNativeFileChooser() const {
   #if JUCE_ANDROID
    return false;
   #else
    return true;
   #endif
}

juce::File KitEditor::defaultKitDirectory() const {
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("kits");
    dir.createDirectory();
    return dir;
}

juce::File KitEditor::rememberedDirectory() const {
    const auto saved = settings.getValue("kitDirectory", "");

    if (saved.isNotEmpty()) {
        juce::File dir(saved);

        if (dir.isDirectory())
            return dir;
    }

    return defaultKitDirectory();
}

void KitEditor::rememberDirectoryOf(const juce::File& file) {
    const auto parent = file.getParentDirectory();

    if (parent == juce::File())
        return;

    settings.setValue("kitDirectory", parent.getFullPathName());
    settings.saveIfNeeded();
}

juce::String KitEditor::serializeKitFile() const {
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("format", "DrumKickKit");
    root->setProperty("version", 1);

    juce::Array<juce::var> drumsArray;
    drumsArray.ensureStorageAllocated(static_cast<int>(kit.size()));

    for (const auto& drum : kit) {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty("id", juce::String(drum.id));
        obj->setProperty("name", juce::String(drumkick::kitDrumName(drum)));
        obj->setProperty("note", drum.note);
        obj->setProperty("enabled", drum.enabled);
        drumsArray.add(juce::var(obj.get()));
    }

    root->setProperty("drums", drumsArray);
    return juce::JSON::toString(juce::var(root.get()), false);
}

bool KitEditor::loadKitFile(const juce::String& json) {
    const auto parsed = juce::JSON::parse(json);
    auto* root = parsed.getDynamicObject();

    if (root == nullptr || root->getProperty("format").toString() != "DrumKickKit")
        return false;

    auto* drumsArray = root->getProperty("drums").getArray();

    if (drumsArray == nullptr)
        return false;

    std::vector<drumkick::KitDrum> loaded;

    // Tolerant import: keep whatever valid drums we can, resolve catalog ids by
    // id then display name, and let sanitizeKit() migrate legacy ids afterwards.
    for (const auto& item : *drumsArray) {
        auto* obj = item.getDynamicObject();

        if (obj == nullptr)
            continue;

        const auto id = obj->getProperty("id").toString();
        const auto name = obj->getProperty("name").toString();
        const auto enabledValue = obj->getProperty("enabled");
        const auto noteValue = obj->getProperty("note");

        if (! (noteValue.isInt() || noteValue.isDouble()))
            continue;

        const int note = static_cast<int>(noteValue);

        if (note < 0 || note >= 128)
            continue;

        const drumkick::DrumDefinition* definition = drumkick::findCatalogDrum(id.toStdString());

        if (definition == nullptr && name.isNotEmpty())
            definition = drumkick::findCatalogDrumByName(name.toStdString());

        std::string drumId;

        if (definition != nullptr)
            drumId = definition->id;
        else if (id.isNotEmpty())
            drumId = id.toStdString();
        else
            continue;

        if (drumkick::kitHasId(loaded, drumId) || drumkick::kitHasNote(loaded, note))
            continue;

        bool enabled = true;

        if (! enabledValue.isVoid()) {
            // Accept native JSON bool/number as well as string forms ("0"/"false").
            if (enabledValue.isBool())
                enabled = static_cast<bool>(enabledValue);
            else if (enabledValue.isInt() || enabledValue.isInt64() || enabledValue.isDouble())
                enabled = static_cast<double>(enabledValue) != 0.0;
            else {
                const auto text = enabledValue.toString().trim().toLowerCase();
                enabled = text != "0" && text != "false" && text != "no";
            }
        }

        loaded.push_back({ drumId, note, enabled });
    }

    commit(drumkick::sanitizeKit(loaded));
    return true;
}

void KitEditor::chooseSaveFile() {
    const auto dir = rememberedDirectory();
    const auto name = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".drumkit";
    fileChooser = std::make_unique<juce::FileChooser>("Save drum kit", dir.getChildFile(name),
                                                      "*.drumkit", useNativeFileChooser(),
                                                      false, this);
    // The chooser callback can fire after this component is gone; SafePointer
    // guards against that.
    juce::Component::SafePointer<KitEditor> safeThis(this);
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
                                     file = file.withFileExtension(".drumkit");

                                 safeThis->rememberDirectoryOf(file);

                                 if (! file.replaceWithText(safeThis->serializeKitFile())) {
                                     juce::AlertWindow::showMessageBoxAsync(
                                         juce::MessageBoxIconType::WarningIcon, "Save failed",
                                         "Could not write " + file.getFileName(), "OK",
                                         safeThis.getComponent());
                                     return;
                                 }

                                 safeThis->setStatus("Saved " + file.getFileName() + ".");
                             });
}

void KitEditor::chooseLoadFile() {
    const auto dir = rememberedDirectory();
    fileChooser = std::make_unique<juce::FileChooser>("Load drum kit", dir, "*.drumkit",
                                                      useNativeFileChooser(), false, this);
    juce::Component::SafePointer<KitEditor> safeThis(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles,
                             [safeThis](const juce::FileChooser& chooser) {
                                 if (safeThis == nullptr)
                                     return;

                                 const auto file = chooser.getResult();

                                 if (! file.existsAsFile())
                                     return;

                                 safeThis->rememberDirectoryOf(file);

                                 if (! safeThis->loadKitFile(file.loadFileAsString())) {
                                     juce::AlertWindow::showMessageBoxAsync(
                                         juce::MessageBoxIconType::WarningIcon, "Load failed",
                                         "Could not read " + file.getFileName(), "OK",
                                         safeThis.getComponent());
                                     return;
                                 }

                                 safeThis->setStatus("Loaded " + file.getFileName() + ".");
                             });
}
