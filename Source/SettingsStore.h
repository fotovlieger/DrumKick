// JSON-backed application settings persistence.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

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

        const auto text = value.toString().trim().toLowerCase();
        return text == "1" || text == "true" || text == "yes";
    }

    void setValue(const juce::String& key, const juce::var& value) {
        data->setProperty(juce::Identifier(key), value);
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

        if (file.replaceWithText(juce::JSON::toString(juce::var(data.get()), true)))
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

        const auto parsed = juce::JSON::parse(file.loadFileAsString());

        if (auto* object = parsed.getDynamicObject())
            data = juce::DynamicObject::Ptr(object);
    }

    juce::File folder;
    juce::File file;
    juce::DynamicObject::Ptr data;
    bool dirty = false;
};
