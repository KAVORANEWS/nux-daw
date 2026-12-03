#pragma once

#include "../Engine/AudioEngine.h"
#include "NuxLookAndFeel.h"

namespace nux
{
    /**
        16 / 32-step Studio Beat & Groove Sequencer bound to the active Instrument Track.
          * Left-click step: toggle on / off
          * Shift + click step: cycle velocity (Normal 78% -> Accent 100% -> Ghost 42%)
          * Right-click step: clear step
          * Click row label on left: audition that drum / synth pitch
          * "Write to Timeline": creates a MIDI clip on the track with full Undo support
    */
    class StepSequencerView : public juce::Component,
                              private juce::ChangeListener,
                              private juce::Timer
    {
    public:
        explicit StepSequencerView (AudioEngine& e);
        ~StepSequencerView() override;

        void setTargetTrack (Track* t);
        std::function<void (Track*, std::shared_ptr<Clip>)> onClipCommitted;

        void paint (juce::Graphics& g) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;

    private:
        Track* resolveTrack() const;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void syncControls();

        AudioEngine& engine;
        Track* explicitTrack = nullptr;

        juce::Label      titleLabel, swingCaption;
        juce::ComboBox   stepsBox, grooveBox;
        juce::Slider     swingSlider;
        juce::TextButton liveButton { "Live Play" }, commitButton { "Write to Timeline" }, clearButton { "Clear" };

        juce::Rectangle<int> gridArea;
        int labelColWidth = 96;
        int activeStep = -1;
        int auditionNote = -1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepSequencerView)
    };
}
