// MIDI hit queue implementation and Android JNI callbacks.
#include "MidiBridge.h"

namespace {
    drumkick::MidiHitQueue midiHitQueue;
}

#if JUCE_ANDROID
 #include <jni.h>
 #include <juce_core/native/juce_JNIHelpers_android.h>

namespace {
    drumkick::MidiServiceClock midiServiceClock;
    juce::SpinLock midiServiceClockLock;
    juce::SpinLock androidMidiLock;
    juce::String androidMidiStatus { "No MIDI input - connect drumkit" };
}

extern "C"
{
    JNIEXPORT void JNICALL Java_com_drumkick_app_AndroidMidi_nativeNoteOn (JNIEnv*, jclass, jint note,
                                                                           jint velocity, jlong timestampNanos) {
        // Velocity is not used yet; hits are characterised only by timing.
        juce::ignoreUnused(velocity);

        const double receiptMs = juce::Time::getMillisecondCounterHiRes();
        const double serviceMs = static_cast<double>(timestampNanos) / 1000000.0;
        double hitMs = receiptMs;
        {
            const juce::SpinLock::ScopedLockType lock(midiServiceClockLock);
            hitMs = midiServiceClock.estimateEventMs(receiptMs, serviceMs);
        }
        queueMidiHit(static_cast<int>(note), hitMs);
    }

    JNIEXPORT void JNICALL Java_com_drumkick_app_AndroidMidi_nativeStatus (JNIEnv* env, jclass, jstring status) {
        if (status == nullptr)
            return;

        const char* utf = env->GetStringUTFChars(status, nullptr);

        if (utf != nullptr) {
            {
                const juce::SpinLock::ScopedLockType lock(androidMidiLock);
                androidMidiStatus = juce::String::fromUTF8(utf);
            }
            env->ReleaseStringUTFChars(status, utf);
        }
    }
}
#endif

void queueMidiHit(int note, double timeMs) {
    midiHitQueue.push(note, timeMs);
}

std::vector<drumkick::MidiHit> takePendingMidiHits() {
    return midiHitQueue.takeAll();
}

juce::String getAndroidMidiStatus() {
   #if JUCE_ANDROID
    const juce::SpinLock::ScopedLockType lock(androidMidiLock);
    return androidMidiStatus;
   #else
    return {};
   #endif
}

void clearAndroidSavedMidiDevice() {
   #if JUCE_ANDROID
    // Lookups use JNI reflection where a missing class/method leaves a pending
    // exception; clear it so later JNI calls on this thread don't fail.
    if (auto* env = juce::getEnv()) {
        if (auto* cls = env->FindClass("com/drumkick/app/AndroidMidi")) {
            if (auto* method = env->GetStaticMethodID(cls, "clearSavedDevice", "()V")) {
                env->CallStaticVoidMethod(cls, method);

                if (env->ExceptionCheck())
                    env->ExceptionClear();
            }
            else {
                env->ExceptionClear();
            }

            env->DeleteLocalRef(cls);
        }
        else {
            env->ExceptionClear();
        }
    }
   #endif
}
