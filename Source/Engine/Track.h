#pragma once

#include "Clip.h"
#include "NuxSynth.h"

namespace nux
{
    /**
        One mixer channel + the clips living on it.

        Threading model: the message thread creates / edits tracks while holding
        AudioEngine::lock; the audio thread only reads them after a successful try-lock.
        Parameters that change continuously (volume, pan, EQ ...) are atomics.
    */
    class Track
    {
    public:
        enum class Type { audio, instrument };

        Track (Type t, const juce::String& trackName, juce::Colour c);
        ~Track();

        const Type type;
        juce::String name;
        juce::Colour colour;

        std::atomic<float> volumeDb { 0.0f };
        std::atomic<float> pan      { 0.0f };    // -1 .. 1
        std::atomic<float> eqLow    { 0.0f };    // dB
        std::atomic<float> eqMid    { 0.0f };
        std::atomic<float> eqHigh   { 0.0f };
        std::atomic<bool>  mute     { false };
        std::atomic<bool>  solo     { false };
        std::atomic<bool>  armed    { false };
        std::atomic<float> peakL    { 0.0f };    // written by audio thread, reset by meters
        std::atomic<float> peakR    { 0.0f };

        SynthParams synthParams;
        std::vector<std::shared_ptr<Clip>> clips;

        // gain smoothing state, owned by the audio thread
        float lastGainL = 0.0f, lastGainR = 0.0f;

        void prepare (double sampleRate, int maxBlockSize);
        void requestAllNotesOff() { notesOffRequested = true; }

        /** Renders [startSample, startSample + n) of this track into buf (stereo, pre-cleared). */
        void render (juce::AudioBuffer<float>& buf, int n, juce::int64 startSample,
                     bool playing, double bpm, const juce::MidiBuffer* liveMidi);

        // --- plugin slot (VST3 instrument on instrument tracks, insert effect otherwise)
        void setPlugin (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::PluginDescription& desc);
        void clearPlugin();
        juce::AudioPluginInstance* getPlugin() const { return plugin.get(); }
        const juce::PluginDescription& getPluginDescription() const { return pluginDesc; }

    private:
        using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                      juce::dsp::IIR::Coefficients<float>>;

        void mixAudioClip (const Clip& clip, juce::AudioBuffer<float>& buf, int n,
                           juce::int64 startSample, double bpm);
        void collectMidi (const Clip& clip, int n, double beat0, double beat1);
        void processPlugin (juce::AudioBuffer<float>& buf, int n);
        void applyEq (juce::AudioBuffer<float>& buf, int n);
        void updateEqCoefficients (float lo, float mid, float hi);
        void preparePlugin (juce::AudioPluginInstance& p);

        double sampleRate = 44100.0;
        int maxBlock = 512;

        juce::Synthesiser synth;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> pluginBuffer;
        std::atomic<bool> notesOffRequested { false };

        Filter lowShelf, midPeak, highShelf;
        float appliedLo = 1.0e9f, appliedMid = 1.0e9f, appliedHi = 1.0e9f;

        juce::CriticalSection pluginLock;
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::PluginDescription pluginDesc;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Track)
    };
}
