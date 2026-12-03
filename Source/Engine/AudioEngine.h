#pragma once

#include "Track.h"
#include <deque>

namespace nux
{
    /**
        The heart of nux: owns the audio device, tracks, clips, markers, undo history,
        transport, recording, multi-format bounce and stem export.

        Threading rules:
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
        enum class ExportFormat
        {
            wav16,
            wav24,
            wav32f,
            flac24,
            ogg
        };

        AudioEngine();
        ~AudioEngine() override;

        void initialise (bool openHardwareDevices = true);
        void shutdown();

        // --- shared services -----------------------------------------------------------------
        juce::AudioDeviceManager       deviceManager;
        juce::AudioFormatManager       formatManager;
        juce::AudioPluginFormatManager pluginFormats;
        juce::KnownPluginList          knownPlugins;
        juce::MidiKeyboardState        keyboardState;
        juce::ApplicationProperties    props;
        juce::CriticalSection          lock;

        juce::File getDeadMansPedalFile() const;
        juce::File getRecordingsDirectory() const;
        juce::String getActiveDeviceSummary() const;

        // --- undo / redo ---------------------------------------------------------------------
        void pushUndoState (const juce::String& actionName);
        bool canUndo() const;
        bool canRedo() const;
        juce::String getUndoDescription() const;
        juce::String getRedoDescription() const;
        bool undo();
        bool redo();
        void clearUndoHistory();

        // --- tracks & markers ----------------------------------------------------------------
        std::vector<std::unique_ptr<Track>> tracks;
        std::vector<Marker>                 markers;
        std::function<void (Track*)>        onTrackWillBeRemoved;
        std::function<void()>               onBeforeProjectClear;

        Track* addTrack (Track::Type type, const juce::String& customName = {});
        Track* addDrumTrack();
        void   removeTrack (Track* t);
        int    indexOfTrack (const Track* t) const;
        Track* findTrackOwning (const Clip* clip) const;
        void   setLiveTrack (Track* t);
        Track* getLiveTrack() const { return liveTrack; }

        void addMarker (double beat, const juce::String& markerName, juce::Colour col = {});
        void removeMarker (int index);
        void renameMarker (int index, const juce::String& newName);

        // --- clips ---------------------------------------------------------------------------
        std::shared_ptr<AudioData> loadAudioData (const juce::File& file);
        void registerAudioDataInPool (const juce::String& key, std::shared_ptr<AudioData> data);
        std::shared_ptr<Clip> importAudioClip (Track& t, const juce::File& file, double startBeat);
        std::shared_ptr<Clip> addMidiClip (Track& t, double startBeat, double lengthBeats);
        std::shared_ptr<Clip> commitStepPatternToClip (Track& t, double startBeat, int numBars = 2);
        void deleteClip (const std::shared_ptr<Clip>& clip);
        void moveClip (const std::shared_ptr<Clip>& clip, Track& to, double newStartBeat);
        void setClipLength (const std::shared_ptr<Clip>& clip, double beats);
        std::shared_ptr<Clip> duplicateClip (const std::shared_ptr<Clip>& clip);
        std::shared_ptr<Clip> splitClip (const std::shared_ptr<Clip>& clip, double atBeat);
        double getProjectEndBeat() const;

        // --- transport & master --------------------------------------------------------------
        std::atomic<bool>   playing         { false };
        std::atomic<bool>   recording       { false };
        std::atomic<bool>   loopEnabled     { false };
        std::atomic<bool>   metronomeOn     { false };
        std::atomic<bool>   countInEnabled  { false };
        std::atomic<bool>   masterLimiterOn { true };
        std::atomic<double> bpm             { 120.0 };
        std::atomic<double> loopStartBeat   { 0.0 };
        std::atomic<double> loopEndBeat     { 16.0 };
        std::atomic<int>    beatsPerBar     { 4 };
        std::atomic<float>  masterDb        { 0.0f };
        std::atomic<float>  masterPeakL     { 0.0f };
        std::atomic<float>  masterPeakR     { 0.0f };
        std::atomic<float>  cpuLoad         { 0.0f };

        bool   isPlaying() const   { return playing.load(); }
        bool   isRecording() const { return recording.load(); }
        void   play();
        void   stopTransport();
        void   panicAllNotesOff();
        void   returnToStart();
        void   setPositionBeats (double beats);
        double getPositionBeats() const;
        double getPositionSeconds() const;
        void   setBpm (double newBpm);
        double getSampleRate() const { return sampleRate.load(); }
        void   prepareForOffline (double sr, int blockSize) { prepareEngine (sr, blockSize); }

        bool startRecording (juce::String& errorMessage);
        void stopRecording();

        // --- plugins -------------------------------------------------------------------------
        juce::String loadPlugin (Track& t, const juce::PluginDescription& desc,
                                 Track::PluginSlot slot);
        void removePlugin (Track& t, Track::PluginSlot slot);

        // --- project & export ----------------------------------------------------------------
        juce::File currentProjectFile;
        void newProject();
        void loadDemoProject();
        bool saveProject (const juce::File& file);
        juce::Result loadProject (const juce::File& file);

        bool renderToFile (const juce::File& file, double startBeat, double endBeat,
                           ExportFormat format, juce::String& error);
        bool renderToFile (const juce::File& file, double startBeat, double endBeat, juce::String& error)
        {
            return renderToFile (file, startBeat, endBeat, ExportFormat::wav24, error);
        }
        bool exportStems (const juce::File& directory, double startBeat, double endBeat,
                          ExportFormat format, int& exportedCount, juce::String& error);

        static juce::String extensionForFormat (ExportFormat format);

        // --- AudioIODeviceCallback / MidiInputCallback ---------------------------------------
        void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
        void audioDeviceStopped() override;
        void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                               float* const* outputChannelData, int numOutputChannels,
                                               int numSamples, const juce::AudioIODeviceCallbackContext& context) override;
        void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;

        // Public render entry point for offline rendering and automated self-tests
        void renderOfflineBlock (juce::AudioBuffer<float>& output, int numSamples);

    private:
        struct UndoEntry
        {
            juce::String action;
            std::unique_ptr<juce::XmlElement> xml;
        };

        struct Take
        {
            Track* track = nullptr;
            juce::File file;
            std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
            double inputLatencySeconds = 0.0;
        };

        struct RecEvent { int note; bool on; float velocity; double beat; };

        std::unique_ptr<juce::XmlElement> serializeStateToXml (const juce::File& baseDir, bool includePluginBinary) const;
        juce::Result restoreStateFromXml (const juce::XmlElement& xml, const juce::File& baseDir, bool loadPlugins);
        std::unique_ptr<juce::AudioFormatWriter> createFormatWriter (std::unique_ptr<juce::FileOutputStream>& stream,
                                                                     double sr, ExportFormat format);

        void changeListenerCallback (juce::ChangeBroadcaster* source) override;
        void prepareEngine (double sr, int blockSize);
        void renderChunk (float* const* outputs, int numOutputs, int outOffset, int n, bool useLiveInput);
        void renderMetronome (int offset, int n, juce::int64 pos, double sr, double tempo);
        void applyMasterLimiter (float& l, float& r);
        void clearTracks (std::vector<std::unique_ptr<Track>>& removed);

        std::atomic<double>      sampleRate { 44100.0 };
        std::atomic<juce::int64> positionSamples { 0 };
        int maxBlock = 1024;

        juce::AudioBuffer<float>   masterBuf, scratch;
        juce::MidiBuffer           liveMidi, segLive;
        juce::MidiMessageCollector midiCollector;
        float lastMasterGain = 1.0f;
        float limiterEnv     = 0.0f;

        // metronome + count-in
        int clickPos = 1 << 30;
        float clickFreq = 1000.0f;
        std::atomic<int> countInSamplesRemaining { 0 };

        // audio data memory pool (for instant undo/redo without disk reload)
        std::map<juce::String, std::shared_ptr<AudioData>> audioPool;

        // undo / redo stacks
        static constexpr size_t kMaxUndoEntries = 64;
        std::deque<UndoEntry> undoStack;
        std::deque<UndoEntry> redoStack;

        // live input + recording
        Track* liveTrack = nullptr;
        Track* midiRecordTrack = nullptr;
        bool   offlineRendering = false;
        bool   hardwareOpen = false;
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
