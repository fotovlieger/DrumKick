// JSON-backed application settings persistence.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// Minimal JSON key/value store persisted to <appdata>/DrumKick/settings.js.
// Writes are lazy: setValue marks dirty, saveIfNeeded() flushes (called on
// close, reset and after user gestures). Missing keys read back as void so each
// getter can apply its own fallback.
class SettingsStore {
public:
    SettingsStore() {
        folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                     .getChildFile("DrumKick");
        file = folder.getChildFile("settings.js");
        data = new juce::DynamicObject();
        load();
    }

    ~SettingsStore() {
        saveIfNeeded();
    }

    bool containsKey(const juce::String& key) const {
        return data->hasProperty(juce::Identifier(key));
    }

    juce::String getValue(const juce::String& key, const juce::String& fallback = {}) const {
        const auto value = findValue(key);
        return value.isVoid() ? fallback : value.toString();
    }

    double getDoubleValue(const juce::String& key, double fallback = 0.0) const {
        const auto value = findValue(key);

        if (value.isVoid())
            return fallback;

        if (value.isDouble() || value.isInt() || value.isInt64() || value.isBool())
            return static_cast<double>(value);

        return value.toString().getDoubleValue();
    }

    int getIntValue(const juce::String& key, int fallback = 0) const {
        const auto value = findValue(key);

        if (value.isVoid())
            return fallback;

        if (value.isDouble() || value.isInt() || value.isInt64() || value.isBool())
            return static_cast<int>(value);

        return value.toString().getIntValue();
    }

    bool getBoolValue(const juce::String& key, bool fallback = false) const {
        const auto value = findValue(key);

        if (value.isVoid())
            return fallback;

        if (value.isBool())
            return static_cast<bool>(value);

        if (value.isDouble() || value.isInt() || value.isInt64())
            return static_cast<double>(value) != 0.0;

        // Permissive text fallback for hand-edited or legacy string values.
        const auto text = value.toString().trim().toLowerCase();
        return text == "1" || text == "true" || text == "yes";
    }

    void setValue(const juce::String& key, const juce::var& value) {
        const auto id = juce::Identifier(key);

        if (data->hasProperty(id) && data->getProperty(id) == value)
            return;

        data->setProperty(id, value);
        dirty = true;
    }

    void removeValue(const juce::String& key) {
        const auto id = juce::Identifier(key);

        if (! data->hasProperty(id))
            return;

        data->removeProperty(id);
        dirty = true;
    }

    void saveIfNeeded() {
        if (! dirty)
            return;

        folder.createDirectory();

        if (file.replaceWithText(juce::JSON::toString(juce::var(data.get()), false)))
            dirty = false;
    }

private:
    // Missing keys come back as void; each getter supplies its own fallback.
    juce::var findValue(const juce::String& key) const {
        const auto id = juce::Identifier(key);
        return data->hasProperty(id) ? data->getProperty(id) : juce::var();
    }

    void load() {
        if (! file.existsAsFile())
            return;

        // If the file is corrupt/not an object, keep the empty default store.
        const auto parsed = juce::JSON::parse(file.loadFileAsString());

        if (auto* object = parsed.getDynamicObject())
            data = juce::DynamicObject::Ptr(object);
    }

    juce::File folder;
    juce::File file;
    juce::DynamicObject::Ptr data;
    bool dirty = false;
};
