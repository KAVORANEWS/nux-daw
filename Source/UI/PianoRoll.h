#pragma once

#include "../Engine/AudioEngine.h"
#include "NuxLookAndFeel.h"
#include "SyncViewport.h"

namespace nux
{
    /**
        Pro MIDI Note & Velocity Editor for the selected MIDI clip.
        Includes grid snap (incl. triplets), musical scale highlighting, quantize,
        semitone/octave transpose, undo integration, and a dedicated bottom Velocity Lane.
    */
    class PianoRoll : public juce::Component,
                      private juce::ChangeListener,
                      private juce::Timer
    {
    public:
        explicit PianoRoll (AudioEngine& e);
        ~PianoRoll() override;

        void setClip (std::shared_ptr<Clip> newClip);
        std::shared_ptr<Clip> getClip() const { return clip; }

        void quantizeNotes();
        void transposeNotes (int semitones);

        void paint (juce::Graphics& g) override;
        void resized() override;

        static constexpr int rowHeight     = 14;
        static constexpr int keysWidth     = 58;
        static constexpr int toolbarHeight = 32;
        static constexpr int velocityHeight = 58;

    private:
        class Grid;
        class Keys;
        class VelocityLane;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void updateGridSize();
        void updateInfo();
        double getSnapBeats() const;
        void zoomBy (double factor);

        AudioEngine& engine;
        std::shared_ptr<Clip> clip;

        double pixelsPerBeat  = 84.0;
        int    snapId         = 3;   // 1=1/4, 2=1/8, 3=1/16, 4=1/32, 5=1/8T, 6=1/16T
        int    scaleId        = 0;   // 0=Off, 1=Major, 2=Minor, ...
        int    scaleRoot      = 5;   // F by default (matches Demo Song!)
        double lastNoteLength = 0.5;

        juce::Label      infoLabel, snapCaption, scaleCaption;
        juce::ComboBox   snapBox, rootBox, scaleBox;
        juce::TextButton quantizeButton { "Quantize" },
                         downSemiBtn { "-1" }, upSemiBtn { "+1" },
                         downOctBtn { "-12" }, upOctBtn { "+12" },
                         zoomInButton { "+" }, zoomOutButton { "-" }, clearButton { "Clear" };

        SyncViewport viewport;
        std::unique_ptr<Grid>         grid;
        std::unique_ptr<Keys>         keys;
        std::unique_ptr<VelocityLane> velocityLane;

        int lastPlayheadX = -1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
    };
}
