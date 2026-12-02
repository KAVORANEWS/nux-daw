#pragma once

#include "../Engine/AudioEngine.h"
#include "ArrangementView.h"
#include "MixerView.h"
#include "PianoRoll.h"
#include "TransportBar.h"

namespace nux
{
    /** Draggable bar between the arrangement and the bottom panel. */
    class Splitter : public juce::Component
    {
    public:
        std::function<void (int)> onDragToY;     // y in parent coordinates

        Splitter() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (isMouseOverOrDragging() ? colours::accent : colours::outline);
        }

        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (onDragToY && getParentComponent() != nullptr)
                onDragToY (e.getEventRelativeTo (getParentComponent()).getPosition().y);
        }
    };

    /** On-screen / computer-keyboard piano that plays the selected synth track. */
    class KeyboardPanel : public juce::Component
    {
    public:
        explicit KeyboardPanel (juce::MidiKeyboardState& state)
            : keyboard (state, juce::MidiKeyboardComponent::horizontalKeyboard)
        {
            keyboard.setKeyWidth (38.0f);
            keyboard.setLowestVisibleKey (36);
            keyboard.setOctaveForMiddleC (3);
            keyboard.setVelocity (0.8f, true);
            addAndMakeVisible (keyboard);

            hint.setText ("Select a synth track, then play with the mouse, a MIDI keyboard, or your computer keyboard "
                          "(A W S E D F T G Y H U J K ...  -  Z / X change octave).  Arm the track and press Record to capture notes.",
                          juce::dontSendNotification);
            hint.setColour (juce::Label::textColourId, colours::textDim);
            hint.setFont (uiFont (12.0f));
            addAndMakeVisible (hint);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 8);
            hint.setBounds (r.removeFromTop (34));
            keyboard.setBounds (r.removeFromTop (juce::jmin (r.getHeight(), 170)));
        }

    private:
        juce::MidiKeyboardComponent keyboard;
        juce::Label hint;
    };

    class MainComponent : public juce::Component,
                          public juce::MenuBarModel,
                          private juce::ChangeListener
    {
    public:
        MainComponent();
        ~MainComponent() override;

        void paint (juce::Graphics& g) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;
        void mouseDown (const juce::MouseEvent& e) override;

        // MenuBarModel
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
        void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    private:
        enum MenuId
        {
            fileNew = 1, fileOpen, fileSave, fileSaveAs, fileImport, fileExport, fileQuit,
            editAddAudio, editAddSynth, editDeleteTrack, editDeleteClip, editDuplicate, editSplit,
            transportPlay, transportRecord, transportRewind, transportLoop, transportClick,
            optionsAudio, optionsPlugins,
            helpAbout
        };

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void perform (int menuId);

        void newProjectWithDemo();
        void confirmDiscard (std::function<void()> then);
        void openProject();
        void saveProject (bool forceDialog);
        void importAudio (Track* target, double beat);
        void exportWav();
        void showAudioSettings();
        void showPluginManager();
        void showError (const juce::String& title, const juce::String& message);
        void updateTitle();

        AudioEngine engine;

        juce::MenuBarComponent menuBar;
        TransportBar transport;
        ArrangementView arrangement;
        Splitter splitter;
        MixerView mixer;
        PianoRoll pianoRoll;
        KeyboardPanel keyboardPanel;
        juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };

        int bottomHeight = 340;
        std::unique_ptr<juce::FileChooser> chooser;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
