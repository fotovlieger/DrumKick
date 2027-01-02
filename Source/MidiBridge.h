// MIDI input bridge: timestamped hit queue and Android JNI callbacks.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <vector>

#include "DrumLogic.h"

inline constexpr const char* noMidiInputStatus = "No MIDI input - connect drumkit";

void queueMidiHit(int note, double timeMs);
std::vector<drumkick::MidiHit> takePendingMidiHits();
juce::String getAndroidMidiStatus();
void clearAndroidSavedMidiDevice();
