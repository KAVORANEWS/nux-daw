#pragma once

#include "../Common.h"

namespace nux
{
    /**
        Lock-free parameter block shared across all voices of one instrument track.
        Supports two synthesis engines inside NUX:
          - Mode 0 (Poly Synth): PolyBLEP / SuperSaw Unison / PWM / 2-Op FM + Sub Osc + Noise
                                 + Cytomic TPT Resonant State-Variable Filter (LP/BP/HP) + ADSR
          - Mode 1 (Studio Drum Kit): 8-piece synthesised 808/909 drum kit with hi-hat choke
    */
    struct SynthParams
    {
        static constexpr int kNumPresets = 8;

        std::atomic<int>   mode         { 0 };       // 0 = Poly Synth, 1 = Studio Drum Kit
        std::atomic<int>   presetIndex  { 0 };       // 0 .. kNumPresets - 1
        std::atomic<int>   waveform     { 4 };       // 0=Sine, 1=Saw, 2=Square, 3=Tri, 4=SuperSaw, 5=Pulse, 6=FM Keys
        std::atomic<float> detune       { 0.24f };   // 0 .. 1 stereo unison spread
        std::atomic<float> subLevel     { 0.22f };   // 0 .. 1 (-1 octave sub)
        std::atomic<float> noiseLevel   { 0.0f };    // 0 .. 1 white noise air

        std::atomic<int>   filterType   { 0 };       // 0 = LowPass, 1 = BandPass, 2 = HighPass
        std::atomic<float> cutoffHz     { 5200.0f }; // 40 .. 18000 Hz
        std::atomic<float> resonance    { 0.22f };   // 0 .. 0.92
        std::atomic<float> filterEnvAmt { 0.35f };   // -1 .. +1

        std::atomic<float> attack       { 0.008f };  // seconds
        std::atomic<float> decay        { 0.24f };
        std::atomic<float> sustain      { 0.68f };   // 0 .. 1
        std::atomic<float> release      { 0.30f };

        static const char* presetName (int idx)
        {
            static constexpr const char* names[kNumPresets] =
            {
                "01  Warm SuperSaw",
                "02  Deep Sub Bass",
                "03  Glass FM Keys",
                "04  Neon Pluck Arp",
                "05  Velvet Lush Pad",
                "06  Retro Pulse Lead",
                "07  Pure Air Flute",
                "08  808 Studio Drum Kit"
            };
            return names[(size_t) juce::jlimit (0, kNumPresets - 1, idx)];
        }

        void applyPreset (int idx)
        {
            idx = juce::jlimit (0, kNumPresets - 1, idx);
            presetIndex = idx;

            switch (idx)
            {
                case 0: // Warm SuperSaw
                    mode = 0; waveform = 4; detune = 0.30f; subLevel = 0.22f; noiseLevel = 0.02f;
                    filterType = 0; cutoffHz = 4600.0f; resonance = 0.22f; filterEnvAmt = 0.38f;
                    attack = 0.012f; decay = 0.32f; sustain = 0.72f; release = 0.38f;
                    break;

                case 1: // Deep Sub Bass
                    mode = 0; waveform = 1; detune = 0.08f; subLevel = 0.68f; noiseLevel = 0.0f;
                    filterType = 0; cutoffHz = 360.0f; resonance = 0.30f; filterEnvAmt = 0.52f;
                    attack = 0.004f; decay = 0.20f; sustain = 0.62f; release = 0.14f;
                    break;

                case 2: // Glass FM Keys
                    mode = 0; waveform = 6; detune = 0.14f; subLevel = 0.10f; noiseLevel = 0.0f;
                    filterType = 0; cutoffHz = 7800.0f; resonance = 0.12f; filterEnvAmt = 0.25f;
                    attack = 0.004f; decay = 0.48f; sustain = 0.32f; release = 0.55f;
                    break;

                case 3: // Neon Pluck Arp
                    mode = 0; waveform = 4; detune = 0.20f; subLevel = 0.28f; noiseLevel = 0.03f;
                    filterType = 0; cutoffHz = 1100.0f; resonance = 0.38f; filterEnvAmt = 0.72f;
                    attack = 0.003f; decay = 0.19f; sustain = 0.12f; release = 0.22f;
                    break;

                case 4: // Velvet Lush Pad
                    mode = 0; waveform = 4; detune = 0.45f; subLevel = 0.25f; noiseLevel = 0.04f;
                    filterType = 0; cutoffHz = 2400.0f; resonance = 0.26f; filterEnvAmt = 0.28f;
                    attack = 0.28f; decay = 0.65f; sustain = 0.82f; release = 0.85f;
                    break;

                case 5: // Retro Pulse Lead
                    mode = 0; waveform = 5; detune = 0.16f; subLevel = 0.35f; noiseLevel = 0.0f;
                    filterType = 0; cutoffHz = 3400.0f; resonance = 0.42f; filterEnvAmt = 0.45f;
                    attack = 0.006f; decay = 0.24f; sustain = 0.75f; release = 0.20f;
                    break;

                case 6: // Pure Air Flute
                    mode = 0; waveform = 0; detune = 0.06f; subLevel = 0.0f; noiseLevel = 0.08f;
                    filterType = 0; cutoffHz = 3800.0f; resonance = 0.15f; filterEnvAmt = 0.15f;
                    attack = 0.075f; decay = 0.25f; sustain = 0.85f; release = 0.32f;
                    break;

                case 7: // 808 Studio Drum Kit
                default:
                    mode = 1; waveform = 1; detune = 0.0f; subLevel = 0.5f; noiseLevel = 0.2f;
                    filterType = 0; cutoffHz = 12000.0f; resonance = 0.1f; filterEnvAmt = 0.0f;
                    attack = 0.002f; decay = 0.28f; sustain = 0.0f; release = 0.18f;
                    break;
            }
        }
    };

    class NuxSound : public juce::SynthesiserSound
    {
    public:
        bool appliesToNote (int) override    { return true; }
        bool appliesToChannel (int) override { return true; }
    };

    /** Stereo Cytomic TPT State-Variable Filter (unconditionally stable under fast modulation). */
    struct StereoSVF
    {
        float ic1L = 0.0f, ic2L = 0.0f;
        float ic1R = 0.0f, ic2R = 0.0f;

        void reset()
        {
            ic1L = ic2L = ic1R = ic2R = 0.0f;
        }

        void processSample (float& left, float& right, float g, float k, int mode)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;

            // Left
            {
                const float v3 = left - ic2L;
                const float v1 = a1 * ic1L + a2 * v3;
                const float v2 = ic2L + a2 * ic1L + a3 * v3;
                ic1L = 2.0f * v1 - ic1L;
                ic2L = 2.0f * v2 - ic2L;
                left = (mode == 0) ? v2 : (mode == 1 ? v1 : (left - k * v1 - v2));
            }

            // Right
            {
                const float v3 = right - ic2R;
                const float v1 = a1 * ic1R + a2 * v3;
                const float v2 = ic2R + a2 * ic1R + a3 * v3;
                ic1R = 2.0f * v1 - ic1R;
                ic2R = 2.0f * v2 - ic2R;
                right = (mode == 0) ? v2 : (mode == 1 ? v1 : (right - k * v1 - v2));
            }
        }
    };

    /** Polyphonic studio voice supporting both subtractive/FM/unison synthesis and 808/909 drum synthesis. */
    class NuxVoice : public juce::SynthesiserVoice
    {
    public:
        explicit NuxVoice (const SynthParams& p) : params (p) {}

        bool canPlaySound (juce::SynthesiserSound* s) override
        {
            return dynamic_cast<NuxSound*> (s) != nullptr;
        }

        bool isPlayingOpenHat() const
        {
            return isVoiceActive() && activeDrumMode && drumKind == DrumKind::openHat;
        }

        void chokeImmediate()
        {
            adsr.reset();
            filterAdsr.reset();
            clearCurrentNote();
        }

        void startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition) override
        {
            const double sr = juce::jmax (8000.0, getSampleRate());
            svf.reset();
            drumTime = 0.0;
            drumHpStateL = 0.0f;
            drumHpStateR = 0.0f;
            drumBp1 = 0.0f;
            drumBp2 = 0.0f;

            activeDrumMode = (params.mode.load() == 1);
            pitchWheelRatio = computePitchWheelRatio (currentPitchWheelPosition);

            if (activeDrumMode)
            {
                startDrumVoice (midiNoteNumber, velocity, sr);
                return;
            }

            baseFreqHz = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber);
            phaseMain = 0.0;
            phaseLeft = 0.31;
            phaseRight = 0.67;
            phaseSub = 0.0;
            phaseMod = 0.0;
            level = velocity * 0.24f;

            adsr.setSampleRate (sr);
            adsr.setParameters ({
                juce::jmax (0.001f, params.attack.load()),
                juce::jmax (0.005f, params.decay.load()),
                juce::jlimit (0.0f, 1.0f, params.sustain.load()),
                juce::jmax (0.005f, params.release.load())
            });
            adsr.noteOn();

            filterAdsr.setSampleRate (sr);
            filterAdsr.setParameters ({
                juce::jmax (0.001f, params.attack.load() * 0.6f),
                juce::jmax (0.02f, params.decay.load() * 1.1f),
                juce::jlimit (0.0f, 1.0f, params.sustain.load() * 0.4f),
                juce::jmax (0.02f, params.release.load())
            });
            filterAdsr.noteOn();
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (activeDrumMode)
            {
                if (! allowTailOff)
                {
                    adsr.reset();
                    clearCurrentNote();
                }
                return;
            }

            if (allowTailOff)
            {
                adsr.noteOff();
                filterAdsr.noteOff();
            }
            else
            {
                adsr.reset();
                filterAdsr.reset();
                clearCurrentNote();
            }
        }

        void pitchWheelMoved (int newPitchWheelValue) override
        {
            pitchWheelRatio = computePitchWheelRatio (newPitchWheelValue);
        }

        void controllerMoved (int, int) override {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int startSample, int numSamples) override
        {
            if (! isVoiceActive() || numSamples <= 0)
                return;

            if (activeDrumMode)
            {
                renderDrumBlock (output, startSample, numSamples);
                return;
            }

            const double sr      = juce::jmax (8000.0, getSampleRate());
            const int    wave    = params.waveform.load();
            const float  det     = params.detune.load();
            const float  subAmt  = params.subLevel.load();
            const float  nseAmt  = params.noiseLevel.load();
            const int    fType   = params.filterType.load();
            const float  baseCut = params.cutoffHz.load();
            const float  res     = juce::jlimit (0.0f, 0.92f, params.resonance.load());
            const float  fEnvAmt = params.filterEnvAmt.load();

            const double freq = baseFreqHz * pitchWheelRatio;
            const double dtMain = juce::jlimit (1.0e-5, 0.48, freq / sr);
            const double spread = 1.0 + (double) det * 0.018;
            const double dtL    = juce::jlimit (1.0e-5, 0.48, (freq / spread) / sr);
            const double dtR    = juce::jlimit (1.0e-5, 0.48, (freq * spread) / sr);
            const double dtSub  = dtMain * 0.5;
            const float  kRes   = 2.0f - 2.0f * res;

            const int numCh = output.getNumChannels();
            float* outL = output.getWritePointer (0, startSample);
            float* outR = numCh > 1 ? output.getWritePointer (1, startSample) : nullptr;

            float gFilter = 0.5f;

            for (int i = 0; i < numSamples; ++i)
            {
                const float ampEnv = adsr.getNextSample();
                const float fltEnv = filterAdsr.getNextSample();

                float sigL = 0.0f;
                float sigR = 0.0f;

                if (wave == 4) // Stereo SuperSaw (3 detuned PolyBLEP saws)
                {
                    const float c  = oscSaw (phaseMain, dtMain);
                    const float lS = oscSaw (phaseLeft, dtL);
                    const float rS = oscSaw (phaseRight, dtR);
                    sigL = (c * 0.52f + lS * 0.48f + rS * 0.16f);
                    sigR = (c * 0.52f + rS * 0.48f + lS * 0.16f);

                    advancePhase (phaseLeft, dtL);
                    advancePhase (phaseRight, dtR);
                }
                else if (wave == 6) // 2-Op FM Keys / Bell
                {
                    const double modIndex = (0.4 + 2.8 * (double) fltEnv);
                    const double modVal = std::sin (juce::MathConstants<double>::twoPi * phaseMod) * modIndex;
                    const float carrier = (float) std::sin (juce::MathConstants<double>::twoPi * phaseMain + modVal);
                    sigL = carrier;
                    sigR = carrier;
                    advancePhase (phaseMod, juce::jmin (0.48, dtMain * 2.0));
                }
                else
                {
                    const float mono = singleOsc (wave, phaseMain, dtMain);
                    if (det > 0.02f)
                    {
                        const float side = singleOsc (wave, phaseLeft, dtL) * det * 0.45f;
                        const float sideR = singleOsc (wave, phaseRight, dtR) * det * 0.45f;
                        sigL = mono * 0.78f + side;
                        sigR = mono * 0.78f + sideR;
                        advancePhase (phaseLeft, dtL);
                        advancePhase (phaseRight, dtR);
                    }
                    else
                    {
                        sigL = mono;
                        sigR = mono;
                    }
                }

                advancePhase (phaseMain, dtMain);

                if (subAmt > 0.001f)
                {
                    const float sub = (float) std::sin (juce::MathConstants<double>::twoPi * phaseSub) * subAmt * 0.75f;
                    sigL += sub;
                    sigR += sub;
                    advancePhase (phaseSub, dtSub);
                }

                if (nseAmt > 0.001f)
                {
                    sigL += nextNoise() * nseAmt * 0.25f;
                    sigR += nextNoise() * nseAmt * 0.25f;
                }

                if ((i & 7) == 0)
                {
                    const float octShift = fEnvAmt * fltEnv * 4.2f;
                    const float modCut = juce::jlimit (35.0f, (float) (sr * 0.45),
                                                       baseCut * std::pow (2.0f, octShift));
                    gFilter = std::tan (juce::MathConstants<float>::pi * modCut / (float) sr);
                }

                svf.processSample (sigL, sigR, gFilter, kRes, fType);

                const float gain = level * ampEnv;
                outL[i] += sigL * gain;
                if (outR != nullptr)
                    outR[i] += sigR * gain;

                if (! adsr.isActive())
                {
                    clearCurrentNote();
                    break;
                }
            }
        }

    private:
        enum class DrumKind { kick, snare, clap, closedHat, openHat, tom, rim, crash };

        static double computePitchWheelRatio (int wheelPos)
        {
            const double norm = ((double) wheelPos - 8192.0) / 8192.0; // -1 .. +1 (±2 semitones)
            return std::pow (2.0, (norm * 2.0) / 12.0);
        }

        static void advancePhase (double& p, double dt)
        {
            p += dt;
            if (p >= 1.0)
                p -= std::floor (p);
        }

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

        static float oscSaw (double p, double dt)
        {
            return (float) (2.0 * p - 1.0 - polyBlep (p, dt));
        }

        static float singleOsc (int wave, double p, double dt)
        {
            switch (wave)
            {
                case 0: return (float) std::sin (juce::MathConstants<double>::twoPi * p);
                case 1: return oscSaw (p, dt);
                case 2:
                {
                    double v = p < 0.5 ? 1.0 : -1.0;
                    v += polyBlep (p, dt);
                    v -= polyBlep (std::fmod (p + 0.5, 1.0), dt);
                    return (float) v;
                }
                case 5: // 25% Pulse
                {
                    constexpr double pw = 0.25;
                    double v = p < pw ? 1.0 : -1.0;
                    v += polyBlep (p, dt);
                    v -= polyBlep (std::fmod (p + (1.0 - pw), 1.0), dt);
                    return (float) v;
                }
                default: // Triangle
                    return (float) (4.0 * std::abs (p - 0.5) - 1.0);
            }
        }

        float nextNoise()
        {
            rngState = rngState * 1664525u + 1013904223u;
            return ((float) (rngState >> 8) / 8388608.0f) - 1.0f;
        }

        void startDrumVoice (int midiNote, float velocity, double sr)
        {
            juce::ignoreUnused (sr);
            level = juce::jlimit (0.05f, 1.0f, velocity) * 0.58f;
            phaseMain = 0.0;
            phaseLeft = 0.0;
            phaseRight = 0.0;
            for (double& mp : metalPhases)
                mp = 0.0;

            // Support standard GM drum notes and higher-octave keyboard play
            switch (midiNote)
            {
                case 35: case 36: drumKind = DrumKind::kick;      drumDuration = 0.46; break;
                case 37:          drumKind = DrumKind::rim;       drumDuration = 0.09; break;
                case 38: case 40: drumKind = DrumKind::snare;     drumDuration = 0.28; break;
                case 39:          drumKind = DrumKind::clap;      drumDuration = 0.32; break;
                case 42: case 44: drumKind = DrumKind::closedHat; drumDuration = 0.075; break;
                case 46:          drumKind = DrumKind::openHat;   drumDuration = 0.38; break;
                case 41: case 43: case 45: case 47: case 48:
                                  drumKind = DrumKind::tom;       drumDuration = 0.34;
                                  tomBaseHz = 78.0 + (double) (midiNote - 41) * 14.0;
                                  break;
                case 49: case 51: drumKind = DrumKind::crash;     drumDuration = 0.95; break;
                default:
                {
                    const int slot = ((midiNote % 8) + 8) % 8;
                    static constexpr DrumKind fallback[8] =
                    {
                        DrumKind::kick, DrumKind::rim, DrumKind::snare, DrumKind::clap,
                        DrumKind::closedHat, DrumKind::tom, DrumKind::openHat, DrumKind::crash
                    };
                    drumKind = fallback[slot];
                    drumDuration = (drumKind == DrumKind::crash) ? 0.90
                                 : (drumKind == DrumKind::kick ? 0.46
                                 : (drumKind == DrumKind::closedHat ? 0.075 : 0.30));
                    tomBaseHz = 105.0;
                    break;
                }
            }
        }

        void renderDrumBlock (juce::AudioBuffer<float>& output, int startSample, int numSamples)
        {
            const double sr = juce::jmax (8000.0, getSampleRate());
            const double invSr = 1.0 / sr;
            const int numCh = output.getNumChannels();
            float* outL = output.getWritePointer (0, startSample);
            float* outR = numCh > 1 ? output.getWritePointer (1, startSample) : nullptr;

            static constexpr double metalFreqs[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };

            for (int i = 0; i < numSamples; ++i)
            {
                const double t = drumTime;
                if (t >= drumDuration)
                {
                    clearCurrentNote();
                    break;
                }

                float sL = 0.0f;
                float sR = 0.0f;

                switch (drumKind)
                {
                    case DrumKind::kick:
                    {
                        const double f = 47.0 + 135.0 * std::exp (-t * 42.0);
                        advancePhase (phaseMain, f * invSr);
                        const float env = (float) std::exp (-t * 7.8);
                        const float click = nextNoise() * (float) std::exp (-t * 180.0) * 0.35f;
                        const float body = (float) std::sin (juce::MathConstants<double>::twoPi * phaseMain) * env;
                        const float driven = std::tanh ((body + click) * 1.75f);
                        sL = sR = driven;
                        break;
                    }

                    case DrumKind::snare:
                    {
                        const double f1 = 182.0 + 90.0 * std::exp (-t * 55.0);
                        const double f2 = 332.0 + 70.0 * std::exp (-t * 55.0);
                        advancePhase (phaseMain, f1 * invSr);
                        advancePhase (phaseLeft, f2 * invSr);
                        const float body = ((float) std::sin (juce::MathConstants<double>::twoPi * phaseMain) * 0.65f
                                          + (float) std::sin (juce::MathConstants<double>::twoPi * phaseLeft) * 0.35f)
                                         * (float) std::exp (-t * 24.0);
                        const float n = nextNoise();
                        drumHpStateL = 0.72f * (drumHpStateL + n - drumPrevNoise);
                        drumPrevNoise = n;
                        const float wires = drumHpStateL * (float) std::exp (-t * 14.5) * 0.85f;
                        sL = std::tanh ((body + wires) * 1.3f);
                        sR = std::tanh ((body + wires * 0.96f) * 1.3f);
                        break;
                    }

                    case DrumKind::clap:
                    {
                        float env = 0.0f;
                        if (t < 0.011)      env = (float) std::exp (-t * 140.0);
                        else if (t < 0.022) env = (float) std::exp (-(t - 0.011) * 140.0);
                        else if (t < 0.033) env = (float) std::exp (-(t - 0.022) * 140.0);
                        else                env = (float) std::exp (-(t - 0.033) * 15.0) * 0.85f;

                        const float nL = nextNoise();
                        const float nR = nextNoise();
                        // Simple resonant bandpass around 1.2 kHz
                        const float f = 2.0f * std::sin (juce::MathConstants<float>::pi * 1250.0f * (float) invSr);
                        drumBp1 += f * (nL - drumBp1 - 0.35f * drumBp2);
                        drumBp2 += f * drumBp1;
                        sL = drumBp1 * env * 1.3f;
                        sR = (drumBp1 * 0.8f + nR * 0.25f) * env * 1.3f;
                        break;
                    }

                    case DrumKind::closedHat:
                    case DrumKind::openHat:
                    case DrumKind::crash:
                    {
                        float cluster = 0.0f;
                        const double pitchScale = (drumKind == DrumKind::crash) ? 0.82 : 1.0;
                        for (size_t m = 0; m < 6; ++m)
                        {
                            advancePhase (metalPhases[m], metalFreqs[m] * pitchScale * invSr);
                            cluster += (metalPhases[m] < 0.5 ? 1.0f : -1.0f);
                        }
                        cluster = (cluster * 0.16f) + nextNoise() * 0.55f;

                        // Highpass for crisp cymbal sizzle
                        drumHpStateL = cluster - drumPrevNoise + 0.35f * drumHpStateL;
                        drumPrevNoise = cluster;

                        const double decayRate = (drumKind == DrumKind::closedHat) ? 52.0
                                               : (drumKind == DrumKind::openHat ? 9.5 : 4.2);
                        const float env = (float) std::exp (-t * decayRate);
                        sL = drumHpStateL * env * 0.52f;
                        sR = (drumHpStateL * 0.92f + nextNoise() * env * 0.08f) * 0.52f;
                        break;
                    }

                    case DrumKind::tom:
                    {
                        const double f = tomBaseHz + 85.0 * std::exp (-t * 28.0);
                        advancePhase (phaseMain, f * invSr);
                        const float env = (float) std::exp (-t * 10.5);
                        sL = sR = std::tanh ((float) std::sin (juce::MathConstants<double>::twoPi * phaseMain) * env * 1.4f);
                        break;
                    }

                    case DrumKind::rim:
                    {
                        advancePhase (phaseMain, 840.0 * invSr);
                        advancePhase (phaseLeft, 1780.0 * invSr);
                        const float env = (float) std::exp (-t * 58.0);
                        const float tone = (float) std::sin (juce::MathConstants<double>::twoPi * phaseMain) * 0.6f
                                         + (float) std::sin (juce::MathConstants<double>::twoPi * phaseLeft) * 0.4f;
                        sL = sR = std::tanh ((tone + nextNoise() * 0.25f) * env * 1.5f);
                        break;
                    }
                }

                outL[i] += sL * level;
                if (outR != nullptr)
                    outR[i] += sR * level;

                drumTime += invSr;
            }
        }

        const SynthParams& params;
        juce::ADSR adsr, filterAdsr;
        StereoSVF svf;

        bool activeDrumMode = false;
        DrumKind drumKind = DrumKind::kick;
        double drumTime = 0.0;
        double drumDuration = 0.3;
        double tomBaseHz = 95.0;
        float drumHpStateL = 0.0f, drumHpStateR = 0.0f, drumPrevNoise = 0.0f;
        float drumBp1 = 0.0f, drumBp2 = 0.0f;
        std::array<double, 6> metalPhases {};

        double baseFreqHz = 440.0;
        double pitchWheelRatio = 1.0;
        double phaseMain = 0.0, phaseLeft = 0.0, phaseRight = 0.0, phaseSub = 0.0, phaseMod = 0.0;
        float level = 0.0f;
        juce::uint32 rngState = 0x12345678u;
    };
}
