#pragma once

#include "Clip.h"
#include "NuxSynth.h"

namespace nux
{
    /** Synthesiser subclass that enforces authentic closed/open hi-hat choke in Drum Kit mode. */
    class NuxSynthesiser : public juce::Synthesiser
    {
    public:
        explicit NuxSynthesiser (const SynthParams& p) : params (p) {}

        void noteOn (int midiChannel, int midiNoteNumber, float velocity) override
        {
            if (params.mode.load() == 1 && (midiNoteNumber == 42 || midiNoteNumber == 44))
            {
                for (int i = 0; i < getNumVoices(); ++i)
                    if (auto* nv = dynamic_cast<NuxVoice*> (getVoice (i)))
                        if (nv->isPlayingOpenHat())
                            nv->chokeImmediate();
            }

            juce::Synthesiser::noteOn (midiChannel, midiNoteNumber, velocity);
        }

    private:
        const SynthParams& params;
    };

    /**
        One studio mixer channel + the clips, automation, synth/drum rack, step pattern and plugins living on it.

        Threading model:
          * The message thread creates / edits tracks, clips and automation while holding AudioEngine::lock.
          * The audio thread only reads them after a successful try-lock.
          * Continuously changing parameters (volume, pan, EQ, FX, synth knobs) are lock-free atomics.
    */
    class Track
    {
    public:
        enum class Type { audio, instrument };
        enum class PluginSlot { instrument, effect };

        Track (Type t, const juce::String& trackName, juce::Colour c);
        ~Track();

        const Type   type;
        juce::String name;
        juce::Colour colour;

        // --- channel strip atomics --------------------------------------------------------------
        std::atomic<float> volumeDb   { 0.0f };    // -60 .. +6 dB
        std::atomic<float> pan        { 0.0f };    // -1 .. +1
        std::atomic<float> eqLow      { 0.0f };    // -12 .. +12 dB
        std::atomic<float> eqMid      { 0.0f };
        std::atomic<float> eqHigh     { 0.0f };
        std::atomic<float> driveDb    { 0.0f };    // 0 .. +18 dB saturation
        std::atomic<float> compAmount { 0.0f };    // 0 .. 1 optical compressor
        std::atomic<float> delayMix   { 0.0f };    // 0 .. 1 tempo-synced ping-pong delay
        std::atomic<float> reverbMix  { 0.0f };    // 0 .. 1 stereo reverb

        std::atomic<bool>  mute       { false };
        std::atomic<bool>  solo       { false };
        std::atomic<bool>  armed      { false };
        std::atomic<bool>  automationEnabled { true };

        std::atomic<float> peakL      { 0.0f };    // raised by audio thread, decayed by UI meters
        std::atomic<float> peakR      { 0.0f };

        // --- musical content & automation -------------------------------------------------------
        SynthParams                        synthParams;
        StepPattern                        stepPattern;
        std::vector<std::shared_ptr<Clip>> clips;
        std::vector<AutomationPoint>       automation;
        bool                               showAutomation = false;

        // gain smoothing state, owned by the audio thread
        float lastGainL = 0.0f, lastGainR = 0.0f;

        void prepare (double sr, int maxBlockSize);
        void requestAllNotesOff() { notesOffRequested = true; }
        void resetFxTails();

        /** Evaluates volume automation in dB at `beat` (or volumeDb if no automation points exist). */
        float effectiveVolumeDb (double beat) const;
        void  setAutomationPoint (double beat, float valueDb);
        void  removeAutomationPoint (int index);

        /** Renders [startSample, startSample + n) of this track into `buf` (stereo, pre-cleared). */
        void render (juce::AudioBuffer<float>& buf, int n, juce::int64 startSample,
                     bool playing, double bpm, const juce::MidiBuffer* liveMidi);

        // --- VST3 slots (separate instrument + insert effect slots) -----------------------------
        void setPlugin (PluginSlot slot, std::unique_ptr<juce::AudioPluginInstance> instance,
                        const juce::PluginDescription& desc);
        void clearPlugin (PluginSlot slot);
        juce::AudioPluginInstance* getPlugin (PluginSlot slot) const;
        const juce::PluginDescription& getPluginDescription (PluginSlot slot) const;

        // Convenience overload for primary slot
        juce::AudioPluginInstance* getPrimaryPlugin() const
        {
            if (type == Type::instrument && instrumentPlugin != nullptr)
                return instrumentPlugin.get();
            return effectPlugin.get();
        }

    private:
        using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                      juce::dsp::IIR::Coefficients<float>>;

        void mixAudioClip (const Clip& clip, juce::AudioBuffer<float>& buf, int n,
                           juce::int64 startSample, double bpm);
        void collectMidi (const Clip& clip, int n, double beat0, double beat1);
        void collectStepPatternMidi (int n, double beat0, double beat1);
        void processPluginInstance (juce::AudioPluginInstance* inst, juce::AudioBuffer<float>& buf,
                                    int n, juce::MidiBuffer& midiMessages);
        void applyDriveAndCompressor (juce::AudioBuffer<float>& buf, int n);
        void applyEq (juce::AudioBuffer<float>& buf, int n);
        void applyDelayAndReverb (juce::AudioBuffer<float>& buf, int n, double bpm);
        void updateEqCoefficients (float lo, float mid, float hi);
        void preparePlugin (juce::AudioPluginInstance& p);

        double sampleRate = 44100.0;
        int    maxBlock   = 512;

        NuxSynthesiser           synth;
        juce::MidiBuffer         midi;
        juce::MidiBuffer         fxEmptyMidi;
        juce::AudioBuffer<float> pluginBuffer;
        juce::AudioBuffer<float> wetBuffer;
        std::atomic<bool>        notesOffRequested { false };

        // EQ
        Filter lowShelf, midPeak, highShelf;
        float appliedLo = 1.0e9f, appliedMid = 1.0e9f, appliedHi = 1.0e9f;

        // Compressor envelope
        float compEnv = 0.0f;

        // Ping-pong stereo delay line
        juce::AudioBuffer<float> delayLine;
        int   delayWritePos = 0;
        float delayLpL = 0.0f, delayLpR = 0.0f;

        // Stereo reverb
        juce::Reverb reverb;
        float appliedRevMix = -1.0f;

        // Plugins
        juce::CriticalSection pluginLock;
        std::unique_ptr<juce::AudioPluginInstance> instrumentPlugin;
        juce::PluginDescription                    instrumentDesc;
        std::unique_ptr<juce::AudioPluginInstance> effectPlugin;
        juce::PluginDescription                    effectDesc;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Track)
    };
}
