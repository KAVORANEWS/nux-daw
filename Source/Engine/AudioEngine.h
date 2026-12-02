#pragma once

#include "Track.h"

namespace nux
{
    /**
        The heart of nux: owns the audio device, the tracks, the transport and the mixer.

        Rules:
          * Only the message thread adds / removes tracks and clips (always while holding `lock`).
          * The audio thread try-locks `lock`; if the message thread is mid-edit it outputs silence
            for that single block rather than blocking.
    */
    class AudioEngine : public juce::AudioIODeviceCallback,
                        public juce::MidiInputCallback,
                        public juce::ChangeBroadcaster,
                        private juce::ChangeListener
    {
    public:
        AudioEngine();
        ~AudioEngine() override;

        void initialise();
        void shutdown();

        // --- shared services -----------------------------------------------------------------
        juce::AudioDeviceManager     deviceManager;
        juce::AudioFormatManager     formatManager;
        juce::AudioPluginFormatManager pluginFormats;
        juce::KnownPluginList        knownPlugins;
        juce::MidiKeyboardState      keyboardState;
        juce::ApplicationProperties  props;
        juce::CriticalSection        lock;

        juce::File getDeadMansPedalFile() const;
        juce::File getRecordingsDirectory() const;

        // --- tracks ---------------------------------------------------------------------------
        std::vector<std::unique_ptr<Track>> tracks;
        std::function<void (Track*)> onTrackWillBeRemoved;
        std::function<void()>        onBeforeProjectClear;

        Track* addTrack (Track::Type type);
        void   removeTrack (Track* t);
        int    indexOfTrack (const Track* t) const;
        Track* findTrackOwning (const Clip* clip) const;
        void   setLiveTrack (Track* t);
        Track* getLiveTrack() const { return liveTrack; }

        // --- clips ----------------------------------------------------------------------------
        std::shared_ptr<AudioData> loadAudioData (const juce::File& file);
        std::shared_ptr<Clip> importAudioClip (Track& t, const juce::File& file, double startBeat);
        std::shared_ptr<Clip> addMidiClip (Track& t, double startBeat, double lengthBeats);
        void deleteClip (const std::shared_ptr<Clip>& clip);
        void moveClip (const std::shared_ptr<Clip>& clip, Track& to, double newStartBeat);
        void setClipLength (const std::shared_ptr<Clip>& clip, double beats);
        std::shared_ptr<Clip> duplicateClip (const std::shared_ptr<Clip>& clip);
        std::shared_ptr<Clip> splitClip (const std::shared_ptr<Clip>& clip, double atBeat);
        double getProjectEndBeat() const;

        // --- transport ------------------------------------------------------------------------
        std::atomic<bool>   playing        { false };
        std::atomic<bool>   recording      { false };
        std::atomic<bool>   loopEnabled    { false };
        std::atomic<bool>   metronomeOn    { false };
        std::atomic<double> bpm            { 120.0 };
        std::atomic<double> loopStartBeat  { 0.0 };
        std::atomic<double> loopEndBeat    { 16.0 };
        std::atomic<int>    beatsPerBar    { 4 };
        std::atomic<float>  masterDb       { 0.0f };
        std::atomic<float>  masterPeakL    { 0.0f };
        std::atomic<float>  masterPeakR    { 0.0f };

        bool   isPlaying() const   { return playing.load(); }
        bool   isRecording() const { return recording.load(); }
        void   play();
        void   stopTransport();
        void   returnToStart();
        void   setPositionBeats (double beats);
        double getPositionBeats() const;
        double getPositionSeconds() const;
        void   setBpm (double newBpm);
        double getSampleRate() const { return sampleRate.load(); }

        bool startRecording (juce::String& errorMessage);
        void stopRecording();

        // --- plugins --------------------------------------------------------------------------
        juce::String loadPlugin (Track& t, const juce::PluginDescription& desc);
        void removePlugin (Track& t);

        // --- project --------------------------------------------------------------------------
        juce::File currentProjectFile;
        void newProject();
        bool saveProject (const juce::File& file);
        juce::Result loadProject (const juce::File& file);
        bool renderToFile (const juce::File& file, double startBeat, double endBeat, juce::String& error);

        // --- AudioIODeviceCallback / MidiInputCallback ----------------------------------------
        void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
        void audioDeviceStopped() override;
        void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                               float* const* outputChannelData, int numOutputChannels,
                                               int numSamples, const juce::AudioIODeviceCallbackContext& context) override;
        void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;

    private:
        struct Take
        {
            Track* track = nullptr;
            juce::File file;
            std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
            double inputLatencySeconds = 0.0;
        };

        struct RecEvent { int note; bool on; float velocity; double beat; };

        void changeListenerCallback (juce::ChangeBroadcaster* source) override;
        void prepareEngine (double sr, int blockSize);
        void renderChunk (float* const* outputs, int numOutputs, int outOffset, int n, bool useLiveInput);
        void renderMetronome (int offset, int n, juce::int64 pos, double sr, double tempo);
        void clearTracks (std::vector<std::unique_ptr<Track>>& removed);

        std::atomic<double> sampleRate { 44100.0 };
        std::atomic<juce::int64> positionSamples { 0 };
        int maxBlock = 1024;

        juce::AudioBuffer<float> masterBuf, scratch;
        juce::MidiBuffer liveMidi, segLive;
        juce::MidiMessageCollector midiCollector;
        float lastMasterGain = 1.0f;

        // metronome
        int clickPos = 1 << 30;
        float clickFreq = 1000.0f;

        // live input + recording
        Track* liveTrack = nullptr;
        Track* midiRecordTrack = nullptr;
        bool offlineRendering = false;
        juce::TimeSliceThread recordThread { "nux recorder" };
        juce::SpinLock takeLock;
        std::vector<std::unique_ptr<Take>> takes;
        juce::SpinLock midiRecLock;
        std::vector<RecEvent> recEvents;
        double recordStartBeat = 0.0;
        bool shutDown = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
    };
}
