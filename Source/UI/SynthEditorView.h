#pragma once

#include "../Engine/AudioEngine.h"
#include "NuxLookAndFeel.h"

namespace nux
{
    /**
        Dedicated Studio Synth & 808 Drum Rack editor for the active instrument track.
        Features four visual hardware modules:
          1. Oscillator (Sine/Saw/Square/Tri/SuperSaw/Pulse/FM + Unison Detune + Sub + Noise + Waveform Scope)
          2. Resonant TPT State-Variable Filter (LP/BP/HP + Cutoff + Resonance + Env Mod + Response Curve)
          3. Amplitude ADSR Envelope (Attack/Decay/Sustain/Release + Interactive Curve Preview)
          4. Channel FX & Live 8-Pad Drum/Chord Trigger Matrix
    */
    class SynthEditorView : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
    {
    public:
        explicit SynthEditorView (AudioEngine& e);
        ~SynthEditorView() override;

        void setTargetTrack (Track* t);
        Track* getTargetTrack() const { return resolveTrack(); }

        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        struct LabeledKnob
        {
            juce::Slider slider;
            juce::Label  caption;
        };

        Track* resolveTrack() const;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void syncFromTrack();
        void initKnob (LabeledKnob& k, const juce::String& title, double lo, double hi,
                       double step, juce::Colour col, bool bipolar = false, double skewMid = 0.0);

        void drawOscPreview (juce::Graphics& g, juce::Rectangle<float> area, const Track& t) const;
        void drawFilterPreview (juce::Graphics& g, juce::Rectangle<float> area, const Track& t) const;
        void drawAdsrPreview (juce::Graphics& g, juce::Rectangle<float> area, const Track& t) const;

        AudioEngine& engine;
        Track* explicitTrack = nullptr;

        juce::Label    trackTitleLabel, modeCaption, presetCaption;
        juce::ComboBox modeBox, presetBox, waveBox, filterTypeBox;

        LabeledKnob detuneKnob, subKnob, noiseKnob;
        LabeledKnob cutoffKnob, resKnob, fltEnvKnob;
        LabeledKnob attackKnob, decayKnob, sustainKnob, releaseKnob;
        LabeledKnob driveKnob, compKnob, delayKnob, reverbKnob;

        std::array<juce::TextButton, 8> triggerPads;
        int heldPadNote = -1;

        juce::Rectangle<int> oscCard, filterCard, adsrCard, fxPadCard;
        juce::Rectangle<float> oscGraphRect, filterGraphRect, adsrGraphRect;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditorView)
    };
}
