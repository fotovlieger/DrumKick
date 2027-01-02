#pragma once

#include <functional>
#include <vector>

#include <juce_audio_utils/juce_audio_utils.h>

#include "SettingsStore.h"

namespace drumkick {
struct LibraryFile {
    juce::String name;
    juce::String reference;

    bool isValid() const noexcept { return reference.isNotEmpty(); }
    bool operator==(const LibraryFile& other) const noexcept { return reference == other.reference; }
    bool operator!=(const LibraryFile& other) const noexcept { return ! (*this == other); }
};

juce::File documentsDirectory();
juce::File defaultLibraryDirectory();
juce::String storedLibraryReference(const SettingsStore& settings);
juce::String storedLibraryDisplayName(const SettingsStore& settings);
bool hasStoredLibrary(const SettingsStore& settings);
bool prepareLibraryReference(const juce::String& reference, bool copySamples,
                             juce::String* displayNameOut = nullptr);
bool prepareStoredLibrary(const SettingsStore& settings, bool copySamples);
void storeLibraryReference(SettingsStore& settings, const juce::String& reference,
                           const juce::String& displayName);
void clearStoredLibrary(SettingsStore& settings);
void releaseLibraryReference(const juce::String& reference);
void chooseLibraryFolder(const SettingsStore& settings, juce::Component* parent,
                         std::unique_ptr<juce::FileChooser>& chooserSlot,
                         std::function<void(const juce::String& reference)> callback);
void chooseLibraryFile(const SettingsStore& settings, const juce::String& subfolder, bool saveMode,
                       const juce::String& suggestedName, const juce::String& expectedExtension,
                       juce::Component* parent, std::unique_ptr<juce::FileChooser>& chooserSlot,
                       std::function<void(LibraryFile)> callback);
std::vector<juce::String> listLibraryFiles(const SettingsStore& settings,
                                           const juce::String& subfolder,
                                           const juce::String& extension);
LibraryFile libraryFileInSubfolder(const SettingsStore& settings, const juce::String& subfolder,
                                   const juce::String& fileName, bool createIfMissing);
LibraryFile libraryFileFromReference(const juce::String& reference);
bool libraryFileExists(const LibraryFile& file);
bool readLibraryFile(const LibraryFile& file, juce::String& textOut);
bool writeLibraryFile(const LibraryFile& file, const juce::String& text);
}
