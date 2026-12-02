#pragma once

#include "../Engine/AudioEngine.h"
#include "NuxLookAndFeel.h"
#include "SyncViewport.h"

namespace nux
{
    /** Note editor for the selected MIDI clip. */
    class PianoRoll : public juce::Component,
                      private juce::ChangeListener,
                      private juce::Timer
    {
    public:
        explicit PianoRoll (AudioEngine& e);
        ~PianoRoll() override;

        void setClip (std::shared_ptr<Clip> newClip);
        std::shared_ptr<Clip> getClip() const { return clip; }

        void paint (juce::Graphics& g) override;
        void resized() override;

        static constexpr int rowHeight = 14;
        static constexpr int keysWidth = 58;
        static constexpr int toolbarHeight = 30;

    private:
        class Grid;
        class Keys;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void updateGridSize();
        void updateInfo();
        double getSnapBeats() const;
        void zoomBy (double factor);

        AudioEngine& engine;
        std::shared_ptr<Clip> clip;

        double pixelsPerBeat = 80.0;
        int snapId = 3;                 // 1 = 1/4, 2 = 1/8, 3 = 1/16, 4 = 1/32
        double lastNoteLength = 0.5;

        juce::Label infoLabel;
        juce::Label snapCaption;
        juce::ComboBox snapBox;
        juce::TextButton zoomInButton { "+" }, zoomOutButton { "-" }, clearButton { "Clear" };

        SyncViewport viewport;
        std::unique_ptr<Grid> grid;
        std::unique_ptr<Keys> keys;

        int lastPlayheadX = -1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
    };
}
