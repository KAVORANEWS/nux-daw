#pragma once

#include "../Common.h"

namespace nux
{
    /** Parameters of the built-in synth, shared (lock-free) by all voices of one track. */
    struct SynthParams
    {
        std::atomic<int>   waveform { 1 };      // 0 sine, 1 saw, 2 square, 3 triangle
        std::atomic<float> attack   { 0.005f };
        std::atomic<float> decay    { 0.15f };
        std::atomic<float> sustain  { 0.7f };
        std::atomic<float> release  { 0.25f };
    };

    class NuxSound : public juce::SynthesiserSound
    {
    public:
        bool appliesToNote (int) override    { return true; }
        bool appliesToChannel (int) override { return true; }
    };

    /** A simple band-limited (PolyBLEP) subtractive-style voice. */
    class NuxVoice : public juce::SynthesiserVoice
    {
    public:
        explicit NuxVoice (const SynthParams& p) : params (p) {}

        bool canPlaySound (juce::SynthesiserSound* s) override
        {
            return dynamic_cast<NuxSound*> (s) != nullptr;
        }

        void startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*, int) override
        {
            phase      = 0.0;
            phaseDelta = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber) / getSampleRate();
            level      = velocity * 0.22f;

            adsr.setSampleRate (getSampleRate());
            adsr.setParameters ({ params.attack.load(), params.decay.load(),
                                  params.sustain.load(), params.release.load() });
            adsr.noteOn();
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (allowTailOff)
            {
                adsr.noteOff();
            }
            else
            {
                adsr.reset();
                clearCurrentNote();
            }
        }

        void pitchWheelMoved (int) override {}
        void controllerMoved (int, int) override {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int startSample, int numSamples) override
        {
            if (! isVoiceActive())
                return;

            const int wave = params.waveform.load();

            for (int i = 0; i < numSamples; ++i)
            {
                const float env    = adsr.getNextSample();
                const float sample = oscillator (wave) * level * env;

                for (int ch = 0; ch < output.getNumChannels(); ++ch)
                    output.addSample (ch, startSample + i, sample);

                phase += phaseDelta;
                if (phase >= 1.0)
                    phase -= 1.0;

                if (! adsr.isActive())
                {
                    clearCurrentNote();
                    break;
                }
            }
        }

    private:
        static double polyBlep (double t, double dt)
        {
            if (t < dt)
            {
                t /= dt;
                return t + t - t * t - 1.0;
            }

            if (t > 1.0 - dt)
            {
                t = (t - 1.0) / dt;
                return t * t + t + t + 1.0;
            }

            return 0.0;
        }

        float oscillator (int wave) const
        {
            switch (wave)
            {
                case 0:  return (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                case 1:  return (float) (2.0 * phase - 1.0 - polyBlep (phase, phaseDelta));
                case 2:
                {
                    double v = phase < 0.5 ? 1.0 : -1.0;
                    v += polyBlep (phase, phaseDelta);
                    v -= polyBlep (std::fmod (phase + 0.5, 1.0), phaseDelta);
                    return (float) v;
                }
                default: return (float) (4.0 * std::abs (phase - 0.5) - 1.0);
            }
        }

        const SynthParams& params;
        juce::ADSR adsr;
        double phase = 0.0, phaseDelta = 0.0;
        float level = 0.0f;
    };
}
