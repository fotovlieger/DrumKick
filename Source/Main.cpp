// DrumKick application entry point and main window setup.
#include <juce_audio_utils/juce_audio_utils.h>

#include "MainComponent.h"

#ifndef JUCE_APPLICATION_VERSION_STRING
 #define JUCE_APPLICATION_VERSION_STRING "0.1.21"
#endif

class DrumKickApplication : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "DrumKick"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String&) override {
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override {
        mainWindow = nullptr;
    }

    bool backButtonPressed() override {
        if (auto* modal = juce::Component::getCurrentlyModalComponent()) {
            modal->exitModalState(0);
            return true;
        }

        return false;
    }

    void systemRequestedQuit() override {
        quit();
    }

    class MainWindow : public juce::DocumentWindow {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name, juce::Colour(0xff1b1e24), DocumentWindow::allButtons) {
           #if JUCE_ANDROID
            setFullScreen(true);
           #else
            setUsingNativeTitleBar(true);
           #endif
            setContentOwned(new MainComponent(), true);
            setResizable(true, true);
            setResizeLimits(720, 420, 2600, 1600);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        void closeButtonPressed() override {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(DrumKickApplication)
