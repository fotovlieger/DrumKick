// DrumKick application entry point and main window setup.
#include <juce_audio_utils/juce_audio_utils.h>

#include "MainComponent.h"

#ifndef JUCE_APPLICATION_VERSION_STRING
#define JUCE_APPLICATION_VERSION_STRING "0.1.101"
#endif

class DrumKickApplication : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "DrumKick"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override {
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override {
        mainWindow = nullptr;
    }

    bool backButtonPressed() override {
        // Priority: dismiss modal dialogs, then full-screen editors, then let
        // Android handle the back press (finish the activity).
        if (auto* modal = juce::Component::getCurrentlyModalComponent()) {
            modal->exitModalState(0);
            return true;
        }

        if (auto* window = mainWindow.get()) {
            if (auto* main = window->getMainContent()) {
                if (main->closeOpenEditors())
                    return true;
            }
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
            #if ! JUCE_ANDROID
            setUsingNativeTitleBar(true);
            #endif
            // The window owns mainContent via setContentOwned(); the raw pointer
            // is only used to reach MainComponent from backButtonPressed().
            mainContent = new MainComponent();
            setContentOwned(mainContent, true);
            setResizable(true, true);
            // Min width keeps the fixed-width top toolbar fitting at all sizes.
            setResizeLimits(800, 420, 2600, 1600);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
            #if JUCE_ANDROID
            juce::Component::SafePointer<MainWindow> safeThis(this);
            juce::MessageManager::callAsync([safeThis] {
                if (safeThis == nullptr)
                    return;

                safeThis->setFullScreen(true);
                juce::Desktop::getInstance().setKioskModeComponent(safeThis.getComponent(), true);
            });
            #endif
        }

        void closeButtonPressed() override {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        bool keyPressed(const juce::KeyPress& key) override {
            auto* focused = juce::Component::getCurrentlyFocusedComponent();

            if (mainContent != nullptr
                && (focused == nullptr
                    || (focused != mainContent && ! mainContent->isParentOf(focused))))
                return mainContent->keyPressed(key);

            return juce::DocumentWindow::keyPressed(key);
        }

        MainComponent* getMainContent() const { return mainContent; }
    private:
        MainComponent* mainContent = nullptr;
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(DrumKickApplication)
