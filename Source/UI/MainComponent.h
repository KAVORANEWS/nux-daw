#pragma once

#include "../Engine/AudioEngine.h"
#include "ArrangementView.h"
#include "MixerView.h"
#include "PianoRoll.h"
#include "StepSequencerView.h"
#include "SynthEditorView.h"
#include "TransportBar.h"

namespace nux
{
    /** Draggable splitter bar between the arrangement timeline and the bottom studio dock. */
    class Splitter : public juce::Component
    {
    public:
        std::function<void (int)> onDragToY;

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

    /** On-screen / QWERTY computer-keyboard piano + studio shortcut cheat-sheet. */
    class KeyboardPanel : public juce::Component
    {
    public:
        explicit KeyboardPanel (juce::MidiKeyboardState& state)
            : keyboard (state, juce::MidiKeyboardComponent::horizontalKeyboard)
        {
            keyboard.setKeyWidth (36.0f);
            keyboard.setLowestVisibleKey (36);
            keyboard.setOctaveForMiddleC (3);
            keyboard.setVelocity (0.82f, true);
            addAndMakeVisible (keyboard);

            hint.setText ("Play the selected Synth / 808 Drum track with your mouse, hardware MIDI controller, or computer keyboard "
                          "(A W S E D F T G Y H U J K ...  •  Z / X shift octave).\n"
                          "Shortcuts:  Space = Play/Stop  •  R = Record  •  Ctrl+Z / Ctrl+Y = Undo/Redo  •  S = Split  •  Ctrl+D = Duplicate  •  "
                          "Q = Quantize  •  F1..F5 = Switch Dock Tabs",
                          juce::dontSendNotification);
            hint.setColour (juce::Label::textColourId, colours::textDim);
            hint.setFont (uiFont (11.5f));
            addAndMakeVisible (hint);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 6);
            hint.setBounds (r.removeFromTop (36));
            r.removeFromTop (4);
            keyboard.setBounds (r.removeFromTop (juce::jmin (r.getHeight(), 165)));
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
        explicit MainComponent (bool openHardwareAudio = true);
        ~MainComponent() override;

        void paint (juce::Graphics& g) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;
        void mouseDown (const juce::MouseEvent& e) override;

        void selectDockTab (int index);
        bool loadProjectFromPath (const juce::File& file);
        AudioEngine& getEngine() { return engine; }
        ArrangementView& getArrangement() { return arrangement; }
        PianoRoll& getPianoRoll() { return pianoRoll; }

        // MenuBarModel
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
        void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    private:
        enum MenuId
        {
            fileNewEmpty = 1, fileLoadDemo, fileOpen, fileSave, fileSaveAs,
            fileImport, fileExportWav24, fileExportFlac, fileExportOgg, fileExportLoop, fileExportStems, fileQuit,

            editUndo, editRedo,
            editAddAudio, editAddSynth, editAddDrums, editDeleteTrack,
            editDeleteClip, editDuplicate, editSplit, editMuteClip, editQuantize, editAddMarker,

            transportPlay, transportRecord, transportRewind, transportLoop, transportClick, transportCountIn, transportPanic,

            viewTabMixer, viewTabSynth, viewTabSteps, viewTabPiano, viewTabKeys,

            optionsAudio, optionsPlugins,
            helpAbout
        };

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void perform (int menuId);

        void newEmptyProject();
        void loadDemoSong();
        void confirmDiscard (std::function<void()> then);
        void openProject();
        void saveProject (bool forceDialog);
        void importAudio (Track* target, double beat);
        void exportMixdown (AudioEngine::ExportFormat fmt, bool loopOnly);
        void exportTrackStems();
        void showAudioSettings();
        void showPluginManager();
        void showError (const juce::String& title, const juce::String& message);
        void updateTitle();

        AudioEngine engine;

        juce::MenuBarComponent menuBar;
        TransportBar           transport;
        ArrangementView        arrangement;
        Splitter               splitter;
        MixerView              mixer;
        SynthEditorView        synthEditor;
        StepSequencerView      stepSequencer;
        PianoRoll              pianoRoll;
        KeyboardPanel          keyboardPanel;
        juce::TabbedComponent  tabs { juce::TabbedButtonBar::TabsAtTop };

        int bottomHeight = 310;
        std::unique_ptr<juce::FileChooser> chooser;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
