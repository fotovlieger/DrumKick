// Shared JSON format validation and session note parsing.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <vector>

#include "DrumLogic.h"

namespace drumkick {
    inline juce::var parseFormattedJson(const juce::String& json, const char* expectedFormat) {
        const auto parsed = juce::JSON::parse(json);
        const auto* root = parsed.getDynamicObject();

        if (root == nullptr || root->getProperty("format").toString() != expectedFormat)
            return {};

        return parsed;
    }

    inline std::vector<MidiHit> parseSessionNoteList(const juce::DynamicObject& root) {
        std::vector<MidiHit> notes;

        if (auto* notesArray = root.getProperty("notes").getArray()) {
            notes.reserve(static_cast<size_t>(notesArray->size()));

            for (const auto& item : *notesArray) {
                auto* obj = item.getDynamicObject();

                if (obj == nullptr)
                    continue;

                const int note = static_cast<int>(obj->getProperty("note"));
                const double timeMs = static_cast<double>(obj->getProperty("time"));

                if (note >= 0 && note < 128 && std::isfinite(timeMs))
                    notes.push_back({ note, timeMs });
            }
        }

        return notes;
    }
}
