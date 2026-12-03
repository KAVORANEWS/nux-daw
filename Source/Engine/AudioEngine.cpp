#include "AudioEngine.h"

namespace nux
{
    static constexpr float kMinDb = -59.5f;

    AudioEngine::AudioEngine()
    {
        formatManager.registerBasicFormats();
        pluginFormats.addDefaultFormats();
        prepareEngine (44100.0, 1024);
    }

    AudioEngine::~AudioEngine()
    {
        shutdown();
    }

    // ---------------------------------------------------------------------------------------------
    //  Life cycle
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::initialise (bool openHardwareDevices)
    {
        juce::PropertiesFile::Options opts;
        opts.applicationName     = "nux";
        opts.filenameSuffix      = ".settings";
        opts.osxLibrarySubFolder = "Application Support";
        opts.folderName          = "nux";
        opts.commonToAllUsers    = false;
        props.setStorageParameters (opts);

        auto* user = props.getUserSettings();
        std::unique_ptr<juce::XmlElement> savedDevice = user != nullptr ? user->getXmlValue ("audioDeviceState") : nullptr;

        if (user != nullptr)
            if (auto plugins = user->getXmlValue ("knownPlugins"))
                knownPlugins.recreateFromXml (*plugins);

        knownPlugins.addChangeListener (this);
        recordThread.startThread();

        hardwareOpen = openHardwareDevices;
        if (openHardwareDevices)
        {
            deviceManager.initialise (2, 2, savedDevice.get(), true);
            deviceManager.addAudioCallback (this);
            deviceManager.addMidiInputDeviceCallback ({}, this);

            for (auto& dev : juce::MidiInput::getAvailableDevices())
                deviceManager.setMidiInputDeviceEnabled (dev.identifier, true);
        }
    }

    void AudioEngine::shutdown()
    {
        if (shutDown)
            return;

        shutDown = true;
        stopTransport();

        if (hardwareOpen)
        {
            deviceManager.removeAudioCallback (this);
            deviceManager.removeMidiInputDeviceCallback ({}, this);
        }

        knownPlugins.removeChangeListener (this);

        if (auto* user = props.getUserSettings())
        {
            if (hardwareOpen)
                if (auto xml = deviceManager.createStateXml())
                    user->setValue ("audioDeviceState", xml.get());

            if (auto plugins = knownPlugins.createXml())
                user->setValue ("knownPlugins", plugins.get());
        }

        props.saveIfNeeded();
        recordThread.stopThread (2000);
    }

    void AudioEngine::changeListenerCallback (juce::ChangeBroadcaster* source)
    {
        if (source == &knownPlugins)
        {
            if (auto* user = props.getUserSettings())
                if (auto xml = knownPlugins.createXml())
                {
                    user->setValue ("knownPlugins", xml.get());
                    props.saveIfNeeded();
                }
        }
    }

    juce::File AudioEngine::getDeadMansPedalFile() const
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("nux").getChildFile ("RecentlyCrashedPluginsList");
    }

    juce::File AudioEngine::getRecordingsDirectory() const
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                       .getChildFile ("nux").getChildFile ("Recordings");
        dir.createDirectory();
        return dir;
    }

    juce::String AudioEngine::getActiveDeviceSummary() const
    {
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            return dev->getTypeName() + "  "
                 + juce::String (dev->getCurrentSampleRate() / 1000.0, 1) + "kHz  "
                 + juce::String (dev->getCurrentBufferSizeSamples()) + " smp";
        }
        return juce::String (sampleRate.load() / 1000.0, 1) + "kHz  No Device";
    }

    void AudioEngine::prepareEngine (double sr, int blockSize)
    {
        const juce::ScopedLock sl (lock);

        sampleRate = juce::jmax (8000.0, sr);
        maxBlock = juce::jmax (64, blockSize);

        masterBuf.setSize (2, maxBlock);
        scratch.setSize (2, maxBlock);
        liveMidi.ensureSize (4096);
        segLive.ensureSize (4096);
        midiCollector.reset (sampleRate.load());
        limiterEnv = 0.0f;

        for (auto& t : tracks)
            t->prepare (sampleRate.load(), maxBlock);
    }

    void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
    {
        prepareEngine (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples());
    }

    void AudioEngine::audioDeviceStopped() {}

    void AudioEngine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
    {
        midiCollector.addMessageToQueue (message);
    }

    // ---------------------------------------------------------------------------------------------
    //  Undo / Redo
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::pushUndoState (const juce::String& actionName)
    {
        auto snap = serializeStateToXml (currentProjectFile.getParentDirectory(), false);
        if (snap == nullptr)
            return;

        if (undoStack.size() >= kMaxUndoEntries)
            undoStack.pop_front();

        undoStack.push_back ({ actionName, std::move (snap) });
        redoStack.clear();
    }

    bool AudioEngine::canUndo() const { return ! undoStack.empty(); }
    bool AudioEngine::canRedo() const { return ! redoStack.empty(); }

    juce::String AudioEngine::getUndoDescription() const
    {
        return undoStack.empty() ? juce::String() : undoStack.back().action;
    }

    juce::String AudioEngine::getRedoDescription() const
    {
        return redoStack.empty() ? juce::String() : redoStack.back().action;
    }

    void AudioEngine::clearUndoHistory()
    {
        undoStack.clear();
        redoStack.clear();
    }

    bool AudioEngine::undo()
    {
        if (undoStack.empty())
            return false;

        auto entry = std::move (undoStack.back());
        undoStack.pop_back();

        if (auto cur = serializeStateToXml (currentProjectFile.getParentDirectory(), false))
            redoStack.push_back ({ entry.action, std::move (cur) });

        restoreStateFromXml (*entry.xml, currentProjectFile.getParentDirectory(), false);
        sendChangeMessage();
        return true;
    }

    bool AudioEngine::redo()
    {
        if (redoStack.empty())
            return false;

        auto entry = std::move (redoStack.back());
        redoStack.pop_back();

        if (auto cur = serializeStateToXml (currentProjectFile.getParentDirectory(), false))
            undoStack.push_back ({ entry.action, std::move (cur) });

        restoreStateFromXml (*entry.xml, currentProjectFile.getParentDirectory(), false);
        sendChangeMessage();
        return true;
    }

    // ---------------------------------------------------------------------------------------------
    //  Tracks & Markers
    // ---------------------------------------------------------------------------------------------

    Track* AudioEngine::addTrack (Track::Type type, const juce::String& customName)
    {
        if ((int) tracks.size() >= kMaxTracks)
            return nullptr;

        int count = 1;
        for (auto& t : tracks)
            if (t->type == type)
                ++count;

        const juce::String trkName = customName.isNotEmpty()
                                       ? customName
                                       : ((type == Track::Type::audio ? "Audio " : "Synth ") + juce::String (count));
        auto track = std::make_unique<Track> (type, trkName, trackColour ((int) tracks.size()));
        track->prepare (sampleRate.load(), maxBlock);
        Track* raw = track.get();

        {
            const juce::ScopedLock sl (lock);
            tracks.push_back (std::move (track));
        }

        sendChangeMessage();
        return raw;
    }

    Track* AudioEngine::addDrumTrack()
    {
        int drumCount = 1;
        for (auto& t : tracks)
            if (t->type == Track::Type::instrument && t->synthParams.mode.load() == 1)
                ++drumCount;

        auto* t = addTrack (Track::Type::instrument, "Drums " + juce::String (drumCount));
        if (t != nullptr)
        {
            t->synthParams.applyPreset (7); // 808 Studio Drum Kit
            t->stepPattern.loadPreset (1, true);
            sendChangeMessage();
        }
        return t;
    }

    void AudioEngine::removeTrack (Track* t)
    {
        if (t == nullptr)
            return;

        if (recording.load())
            stopRecording();

        if (onTrackWillBeRemoved)
            onTrackWillBeRemoved (t);

        std::unique_ptr<Track> dying;
        {
            const juce::ScopedLock sl (lock);

            if (liveTrack == t)       liveTrack = nullptr;
            if (midiRecordTrack == t) midiRecordTrack = nullptr;

            for (auto it = tracks.begin(); it != tracks.end(); ++it)
            {
                if (it->get() == t)
                {
                    dying = std::move (*it);
                    tracks.erase (it);
                    break;
                }
            }
        }

        dying.reset();
        sendChangeMessage();
    }

    int AudioEngine::indexOfTrack (const Track* t) const
    {
        for (size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].get() == t)
                return (int) i;

        return -1;
    }

    Track* AudioEngine::findTrackOwning (const Clip* clip) const
    {
        for (auto& t : tracks)
            for (auto& c : t->clips)
                if (c.get() == clip)
                    return t.get();

        return nullptr;
    }

    void AudioEngine::setLiveTrack (Track* t)
    {
        const juce::ScopedLock sl (lock);

        if (liveTrack == t)
            return;

        if (liveTrack != nullptr)
            liveTrack->requestAllNotesOff();

        liveTrack = (t != nullptr && t->type == Track::Type::instrument) ? t : nullptr;
    }

    void AudioEngine::clearTracks (std::vector<std::unique_ptr<Track>>& removed)
    {
        if (onBeforeProjectClear)
            onBeforeProjectClear();

        const juce::ScopedLock sl (lock);
        liveTrack = nullptr;
        midiRecordTrack = nullptr;
        removed = std::move (tracks);
        tracks.clear();
    }

    void AudioEngine::addMarker (double beat, const juce::String& markerName, juce::Colour col)
    {
        Marker m;
        m.beat = juce::jmax (0.0, beat);
        m.name = markerName.isEmpty() ? ("M" + juce::String ((int) markers.size() + 1)) : markerName;
        m.colour = col.isTransparent() ? trackColour ((int) markers.size() + 2) : col;

        {
            const juce::ScopedLock sl (lock);
            markers.push_back (m);
            std::sort (markers.begin(), markers.end(),
                       [] (const Marker& a, const Marker& b) { return a.beat < b.beat; });
        }

        sendChangeMessage();
    }

    void AudioEngine::removeMarker (int index)
    {
        {
            const juce::ScopedLock sl (lock);
            if (index >= 0 && index < (int) markers.size())
                markers.erase (markers.begin() + index);
        }
        sendChangeMessage();
    }

    void AudioEngine::renameMarker (int index, const juce::String& newName)
    {
        {
            const juce::ScopedLock sl (lock);
            if (index >= 0 && index < (int) markers.size() && newName.isNotEmpty())
                markers[(size_t) index].name = newName;
        }
        sendChangeMessage();
    }

    // ---------------------------------------------------------------------------------------------
    //  Clips
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::registerAudioDataInPool (const juce::String& key, std::shared_ptr<AudioData> data)
    {
        if (key.isNotEmpty() && data != nullptr)
            audioPool[key] = std::move (data);
    }

    std::shared_ptr<AudioData> AudioEngine::loadAudioData (const juce::File& file)
    {
        const juce::String key = file.getFullPathName();
        if (key.isNotEmpty())
        {
            auto cached = audioPool.find (key);
            if (cached != audioPool.end() && cached->second != nullptr)
                return cached->second;
        }

        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));

        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 0x7fffffffLL / 4)
            return nullptr;

        auto data = std::make_shared<AudioData>();
        data->sampleRate = reader->sampleRate;
        data->samples.setSize (juce::jmin (2, (int) reader->numChannels), (int) reader->lengthInSamples);
        reader->read (&data->samples, 0, (int) reader->lengthInSamples, 0, true, true);
        data->buildPeaks();

        if (key.isNotEmpty())
            audioPool[key] = data;

        return data;
    }

    std::shared_ptr<Clip> AudioEngine::importAudioClip (Track& t, const juce::File& file, double startBeat)
    {
        if (t.type != Track::Type::audio)
            return nullptr;

        auto data = loadAudioData (file);
        if (data == nullptr)
            return nullptr;

        auto clip = std::make_shared<Clip>();
        clip->type = Clip::Type::audio;
        clip->name = file.getFileNameWithoutExtension();
        clip->colour = t.colour;
        clip->startBeat = juce::jmax (0.0, startBeat);
        clip->file = file;
        clip->audio = data;
        clip->offsetSeconds = 0.0;
        clip->lengthSeconds = data->getDurationSeconds();

        {
            const juce::ScopedLock sl (lock);
            t.clips.push_back (clip);
        }

        sendChangeMessage();
        return clip;
    }

    std::shared_ptr<Clip> AudioEngine::addMidiClip (Track& t, double startBeat, double lengthBeats)
    {
        if (t.type != Track::Type::instrument)
            return nullptr;

        auto clip = std::make_shared<Clip>();
        clip->type = Clip::Type::midi;
        clip->name = (t.synthParams.mode.load() == 1) ? "Drum Beat" : "MIDI";
        clip->colour = t.colour;
        clip->startBeat = juce::jmax (0.0, startBeat);
        clip->midiLengthBeats = juce::jmax (0.25, lengthBeats);

        {
            const juce::ScopedLock sl (lock);
            t.clips.push_back (clip);
        }

        sendChangeMessage();
        return clip;
    }

    std::shared_ptr<Clip> AudioEngine::commitStepPatternToClip (Track& t, double startBeat, int numBars)
    {
        if (t.type != Track::Type::instrument)
            return nullptr;

        const int steps = juce::jlimit (1, StepPattern::kMaxSteps, t.stepPattern.numSteps);
        const double singleCycleBeats = (double) steps * 0.25;
        const int bpb = juce::jmax (1, beatsPerBar.load());
        const double totalBeats = juce::jmax (singleCycleBeats, (double) juce::jmax (1, numBars) * (double) bpb);
        const int cycles = juce::jmax (1, (int) std::round (totalBeats / singleCycleBeats));

        auto clip = std::make_shared<Clip>();
        clip->type = Clip::Type::midi;
        clip->name = (t.synthParams.mode.load() == 1) ? "Step Beat" : "Step Pattern";
        clip->colour = t.colour;
        clip->startBeat = juce::jmax (0.0, startBeat);
        clip->midiLengthBeats = (double) cycles * singleCycleBeats;

        for (int cyc = 0; cyc < cycles; ++cyc)
        {
            const double base = (double) cyc * singleCycleBeats;
            for (int s = 0; s < steps; ++s)
            {
                const double swingShift = (s % 2 == 1) ? ((double) t.stepPattern.swing * 0.125) : 0.0;
                const double stBeat = base + (double) s * 0.25 + swingShift;

                for (int r = 0; r < StepPattern::kNumRows; ++r)
                {
                    const float vel = t.stepPattern.grid[(size_t) r][(size_t) s];
                    if (vel <= 0.01f)
                        continue;

                    MidiNote mn;
                    mn.note        = juce::jlimit (0, 127, t.stepPattern.pitches[(size_t) r]);
                    mn.startBeat   = stBeat;
                    mn.lengthBeats = 0.22;
                    mn.velocity    = juce::jlimit (0.05f, 1.0f, vel);
                    clip->notes.push_back (mn);
                }
            }
        }

        {
            const juce::ScopedLock sl (lock);
            t.clips.push_back (clip);
        }

        sendChangeMessage();
        return clip;
    }

    void AudioEngine::deleteClip (const std::shared_ptr<Clip>& clip)
    {
        if (clip == nullptr)
            return;

        {
            const juce::ScopedLock sl (lock);

            for (auto& t : tracks)
            {
                auto it = std::find (t->clips.begin(), t->clips.end(), clip);
                if (it != t->clips.end())
                {
                    t->clips.erase (it);
                    t->requestAllNotesOff();
                    break;
                }
            }
        }

        sendChangeMessage();
    }

    void AudioEngine::moveClip (const std::shared_ptr<Clip>& clip, Track& to, double newStartBeat)
    {
        if (clip == nullptr)
            return;

        const bool compatible = (clip->type == Clip::Type::audio) == (to.type == Track::Type::audio);

        {
            const juce::ScopedLock sl (lock);
            clip->startBeat = juce::jmax (0.0, newStartBeat);

            if (compatible)
            {
                for (auto& t : tracks)
                {
                    if (t.get() == &to)
                        continue;

                    auto it = std::find (t->clips.begin(), t->clips.end(), clip);
                    if (it != t->clips.end())
                    {
                        t->clips.erase (it);
                        to.clips.push_back (clip);
                        clip->colour = to.colour;
                        break;
                    }
                }
            }
        }

        sendChangeMessage();
    }

    void AudioEngine::setClipLength (const std::shared_ptr<Clip>& clip, double beats)
    {
        if (clip == nullptr)
            return;

        {
            const juce::ScopedLock sl (lock);
            clip->setLengthBeats (beats, bpm.load());
        }

        sendChangeMessage();
    }

    std::shared_ptr<Clip> AudioEngine::duplicateClip (const std::shared_ptr<Clip>& clip)
    {
        auto* owner = findTrackOwning (clip.get());
        if (owner == nullptr)
            return nullptr;

        auto copy = std::make_shared<Clip> (*clip);
        copy->startBeat = clip->getEndBeat (bpm.load());

        {
            const juce::ScopedLock sl (lock);
            owner->clips.push_back (copy);
        }

        sendChangeMessage();
        return copy;
    }

    std::shared_ptr<Clip> AudioEngine::splitClip (const std::shared_ptr<Clip>& clip, double atBeat)
    {
        auto* owner = findTrackOwning (clip.get());
        if (owner == nullptr)
            return nullptr;

        const double tempo = bpm.load();
        const double start = clip->startBeat;
        const double len   = clip->getLengthBeats (tempo);

        if (atBeat <= start + 0.01 || atBeat >= start + len - 0.01)
            return nullptr;

        const double leftLen = atBeat - start;
        auto right = std::make_shared<Clip> (*clip);

        {
            const juce::ScopedLock sl (lock);

            right->startBeat = atBeat;
            right->fadeInBeats = 0.0;
            clip->fadeOutBeats = 0.0;

            if (clip->type == Clip::Type::audio)
            {
                const double leftSeconds = leftLen * 60.0 / tempo;
                const double rate = clip->getPitchRatio();
                if (! clip->reversed)
                    right->offsetSeconds = clip->offsetSeconds + leftSeconds * rate;
                right->lengthSeconds = clip->lengthSeconds - leftSeconds;
                clip->lengthSeconds  = leftSeconds;
            }
            else
            {
                right->notes.clear();
                std::vector<MidiNote> leftNotes;

                for (auto n : clip->notes)
                {
                    if (n.startBeat >= leftLen)
                    {
                        n.startBeat -= leftLen;
                        right->notes.push_back (n);
                    }
                    else
                    {
                        n.lengthBeats = juce::jmin (n.lengthBeats, leftLen - n.startBeat);
                        leftNotes.push_back (n);
                    }
                }

                right->midiLengthBeats = len - leftLen;
                clip->midiLengthBeats  = leftLen;
                clip->notes = std::move (leftNotes);
            }

            owner->clips.push_back (right);
            owner->requestAllNotesOff();
        }

        sendChangeMessage();
        return right;
    }

    double AudioEngine::getProjectEndBeat() const
    {
        double end = 0.0;
        const double tempo = bpm.load();

        for (auto& t : tracks)
            for (auto& c : t->clips)
                end = juce::jmax (end, c->getEndBeat (tempo));

        return end;
    }

    // ---------------------------------------------------------------------------------------------
    //  Transport
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::play()
    {
        countInSamplesRemaining = 0;
        playing = true;
    }

    void AudioEngine::stopTransport()
    {
        if (recording.load())
            stopRecording();

        countInSamplesRemaining = 0;
        playing = false;

        const juce::ScopedLock sl (lock);
        for (auto& t : tracks)
            t->requestAllNotesOff();
    }

    void AudioEngine::panicAllNotesOff()
    {
        const juce::ScopedLock sl (lock);
        keyboardState.allNotesOff (0);
        for (auto& t : tracks)
            t->resetFxTails();
    }

    void AudioEngine::returnToStart()
    {
        setPositionBeats (0.0);
    }

    double AudioEngine::getPositionBeats() const
    {
        return (double) positionSamples.load() / sampleRate.load() * bpm.load() / 60.0;
    }

    double AudioEngine::getPositionSeconds() const
    {
        return (double) positionSamples.load() / sampleRate.load();
    }

    void AudioEngine::setPositionBeats (double beats)
    {
        beats = juce::jmax (0.0, beats);
        positionSamples = (juce::int64) (beats * 60.0 / bpm.load() * sampleRate.load());

        const juce::ScopedLock sl (lock);
        for (auto& t : tracks)
            t->requestAllNotesOff();
    }

    void AudioEngine::setBpm (double newBpm)
    {
        newBpm = juce::jlimit (20.0, 300.0, newBpm);
        const double beat = getPositionBeats();
        bpm = newBpm;
        positionSamples = (juce::int64) (beat * 60.0 / newBpm * sampleRate.load());
        sendChangeMessage();
    }

    // ---------------------------------------------------------------------------------------------
    //  Recording
    // ---------------------------------------------------------------------------------------------

    bool AudioEngine::startRecording (juce::String& errorMessage)
    {
        if (recording.load())
            return true;

        auto* device = deviceManager.getCurrentAudioDevice();
        const int numIn = device != nullptr ? device->getActiveInputChannels().countNumberOfSetBits() : 0;

        std::vector<Track*> armedAudio;
        Track* armedInstrument = nullptr;

        for (auto& t : tracks)
        {
            if (! t->armed.load())
                continue;

            if (t->type == Track::Type::audio)
                armedAudio.push_back (t.get());
            else if (t.get() == liveTrack || armedInstrument == nullptr)
                armedInstrument = t.get();
        }

        if (armedAudio.empty() && armedInstrument == nullptr)
        {
            errorMessage = "No track is armed for recording.\n\nPress the R button on a track header first.";
            return false;
        }

        if (! armedAudio.empty() && numIn == 0)
        {
            errorMessage = "No audio input is active.\n\nOpen Options > Audio / MIDI Settings and enable an input channel.";
            return false;
        }

        pushUndoState ("Record Take");

        recordStartBeat = getPositionBeats();
        const double sr = sampleRate.load();

        std::vector<std::unique_ptr<Take>> newTakes;
        juce::WavAudioFormat wav;

        for (auto* t : armedAudio)
        {
            auto file = getRecordingsDirectory().getNonexistentChildFile (
                juce::File::createLegalFileName (t->name) + "_take", ".wav");

            auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());
            if (stream == nullptr)
            {
                errorMessage = "Could not create " + file.getFullPathName();
                return false;
            }

            const int chans = juce::jmin (2, numIn);
            std::unique_ptr<juce::AudioFormatWriter> writer (
                wav.createWriterFor (stream.get(), sr, (unsigned int) chans, 24, {}, 0));

            if (writer == nullptr)
            {
                errorMessage = "Could not create a WAV writer.";
                return false;
            }

            stream.release();

            auto take = std::make_unique<Take>();
            take->track = t;
            take->file = file;
            take->inputLatencySeconds = device != nullptr ? (double) device->getInputLatencyInSamples() / sr : 0.0;
            take->writer.reset (new juce::AudioFormatWriter::ThreadedWriter (writer.release(), recordThread, 32768));
            newTakes.push_back (std::move (take));
        }

        {
            const juce::SpinLock::ScopedLockType sl (takeLock);
            takes = std::move (newTakes);
        }
        {
            const juce::SpinLock::ScopedLockType sl (midiRecLock);
            recEvents.clear();
            recEvents.reserve (65536);
        }

        {
            const juce::ScopedLock sl (lock);
            midiRecordTrack = armedInstrument;
            if (armedInstrument != nullptr)
                liveTrack = armedInstrument;
        }

        if (countInEnabled.load())
            countInSamplesRemaining = (int) ((double) beatsPerBar.load() * 60.0 / bpm.load() * sr);
        else
            countInSamplesRemaining = 0;

        recording = true;
        playing = true;
        return true;
    }

    void AudioEngine::stopRecording()
    {
        if (! recording.exchange (false))
            return;

        countInSamplesRemaining = 0;
        const double endBeat = getPositionBeats();

        std::vector<std::unique_ptr<Take>> finished;
        {
            const juce::SpinLock::ScopedLockType sl (takeLock);
            finished = std::move (takes);
            takes.clear();
        }

        std::vector<RecEvent> events;
        {
            const juce::SpinLock::ScopedLockType sl (midiRecLock);
            events = recEvents;
            recEvents.clear();
        }

        Track* midiTrack = midiRecordTrack;
        midiRecordTrack = nullptr;

        for (auto& take : finished)
        {
            take->writer.reset();

            auto data = loadAudioData (take->file);
            if (data == nullptr)
                continue;

            auto clip = std::make_shared<Clip>();
            clip->type = Clip::Type::audio;
            clip->name = take->file.getFileNameWithoutExtension();
            clip->colour = take->track->colour;
            clip->startBeat = recordStartBeat;
            clip->file = take->file;
            clip->audio = data;
            clip->offsetSeconds = juce::jmin (take->inputLatencySeconds, data->getDurationSeconds() * 0.5);
            clip->lengthSeconds = data->getDurationSeconds() - clip->offsetSeconds;

            const juce::ScopedLock sl (lock);
            take->track->clips.push_back (clip);
        }

        if (midiTrack != nullptr && ! events.empty())
        {
            auto clip = std::make_shared<Clip>();
            clip->type = Clip::Type::midi;
            clip->name = "Rec";
            clip->colour = midiTrack->colour;
            clip->startBeat = recordStartBeat;

            std::map<int, std::pair<double, float>> open;
            double lastEnd = 1.0;

            auto closeNote = [&] (int note, double beat)
            {
                auto it = open.find (note);
                if (it == open.end())
                    return;

                MidiNote n;
                n.note = note;
                n.startBeat = juce::jmax (0.0, it->second.first - recordStartBeat);
                n.lengthBeats = juce::jmax (0.0625, beat - it->second.first);
                n.velocity = it->second.second;
                lastEnd = juce::jmax (lastEnd, n.startBeat + n.lengthBeats);
                clip->notes.push_back (n);
                open.erase (it);
            };

            for (auto& e : events)
            {
                if (e.on)
                {
                    closeNote (e.note, e.beat);
                    open[e.note] = { e.beat, e.velocity };
                }
                else
                {
                    closeNote (e.note, e.beat);
                }
            }

            for (auto it = open.begin(); it != open.end();)
            {
                const int note = it->first;
                ++it;
                closeNote (note, juce::jmax (endBeat, recordStartBeat + 0.25));
            }

            clip->midiLengthBeats = std::ceil (juce::jmax (lastEnd, endBeat - recordStartBeat));

            const juce::ScopedLock sl (lock);
            midiTrack->clips.push_back (clip);
        }

        sendChangeMessage();
    }

    // ---------------------------------------------------------------------------------------------
    //  Plugins
    // ---------------------------------------------------------------------------------------------

    juce::String AudioEngine::loadPlugin (Track& t, const juce::PluginDescription& desc,
                                          Track::PluginSlot slot)
    {
        juce::String error;
        auto instance = pluginFormats.createPluginInstance (desc, sampleRate.load(), maxBlock, error);

        if (instance == nullptr)
            return error.isEmpty() ? juce::String ("Could not load plugin.") : error;

        t.setPlugin (slot, std::move (instance), desc);
        sendChangeMessage();
        return {};
    }

    void AudioEngine::removePlugin (Track& t, Track::PluginSlot slot)
    {
        t.clearPlugin (slot);
        sendChangeMessage();
    }

    // ---------------------------------------------------------------------------------------------
    //  Audio callback & Mixer
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                        float* const* outputChannelData, int numOutputChannels,
                                                        int numSamples, const juce::AudioIODeviceCallbackContext&)
    {
        juce::ScopedNoDenormals noDenormals;

        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

        const juce::ScopedTryLock tl (lock);
        if (! tl.isLocked())
            return;

        const bool inCountIn = countInSamplesRemaining.load() > 0;

        if (! inCountIn && recording.load() && playing.load() && inputChannelData != nullptr && numInputChannels > 0)
        {
            const juce::SpinLock::ScopedTryLockType sl (takeLock);
            if (sl.isLocked())
                for (auto& take : takes)
                    if (take->writer != nullptr)
                        take->writer->write (inputChannelData, numSamples);
        }

        int done = 0;
        while (done < numSamples)
        {
            const int n = juce::jmin (numSamples - done, maxBlock);
            renderChunk (outputChannelData, numOutputChannels, done, n, true);
            done += n;
        }

        if (hardwareOpen)
            cpuLoad.store ((float) deviceManager.getCpuUsage());
    }

    void AudioEngine::renderOfflineBlock (juce::AudioBuffer<float>& output, int numSamples)
    {
        output.clear (0, numSamples);
        const juce::ScopedLock sl (lock);

        int done = 0;
        while (done < numSamples)
        {
            const int n = juce::jmin (numSamples - done, maxBlock);
            float* outs[2] =
            {
                output.getWritePointer (0),
                output.getNumChannels() > 1 ? output.getWritePointer (1) : nullptr
            };
            renderChunk (outs, output.getNumChannels(), done, n, false);
            done += n;
        }
    }

    void AudioEngine::applyMasterLimiter (float& l, float& r)
    {
        constexpr float ceiling = 0.985f;
        const float peak = juce::jmax (std::abs (l), std::abs (r));

        if (peak > limiterEnv)
            limiterEnv = 0.25f * limiterEnv + 0.75f * peak;
        else
            limiterEnv = 0.9992f * limiterEnv + 0.0008f * peak;

        if (limiterEnv > ceiling)
        {
            const float gain = ceiling / limiterEnv;
            l *= gain;
            r *= gain;
        }

        l = juce::jlimit (-0.995f, 0.995f, l);
        r = juce::jlimit (-0.995f, 0.995f, r);
    }

    void AudioEngine::renderChunk (float* const* outputs, int numOutputs, int outOffset, int n, bool useLiveInput)
    {
        masterBuf.clear (0, n);

        const bool isPlaying = playing.load();
        const double sr      = sampleRate.load();
        const double tempo   = bpm.load();

        // Optional pre-roll count-in before transport advances
        const int countRem = countInSamplesRemaining.load();
        if (isPlaying && countRem > 0 && ! offlineRendering)
        {
            const int step = juce::jmin (n, countRem);
            renderMetronome (0, step, (juce::int64) (countRem), sr, tempo);
            countInSamplesRemaining.store (countRem - step);
            if (countRem - step > 0)
            {
                const float* left  = masterBuf.getReadPointer (0);
                const float* right = masterBuf.getReadPointer (1);
                for (int ch = 0; ch < numOutputs; ++ch)
                    if (outputs[ch] != nullptr)
                        juce::FloatVectorOperations::copy (outputs[ch] + outOffset, ch == 0 ? left : right, n);
                return;
            }
        }

        juce::int64 pos = positionSamples.load();

        // --- live MIDI (hardware + on-screen / computer keyboard)
        liveMidi.clear();
        if (useLiveInput)
        {
            midiCollector.removeNextBlockOfMessages (liveMidi, n);
            keyboardState.processNextMidiBuffer (liveMidi, 0, n, true);

            if (isPlaying && recording.load() && midiRecordTrack != nullptr && midiRecordTrack == liveTrack)
            {
                const double beatsPerSample = tempo / 60.0 / sr;
                const juce::SpinLock::ScopedTryLockType sl (midiRecLock);

                if (sl.isLocked())
                    for (const auto meta : liveMidi)
                    {
                        const auto m = meta.getMessage();
                        if (m.isNoteOn() || m.isNoteOff())
                            recEvents.push_back ({ m.getNoteNumber(), m.isNoteOn(), m.getFloatVelocity(),
                                                   (double) (pos + meta.samplePosition) * beatsPerSample });
                    }
            }
        }

        bool anySolo = false;
        for (auto& t : tracks)
            anySolo = anySolo || t->solo.load();

        const bool useLoop = loopEnabled.load() && ! recording.load() && ! offlineRendering;

        int remaining = n;
        int segOffset = 0;

        while (remaining > 0)
        {
            int seg = remaining;

            if (isPlaying && useLoop)
            {
                const auto loopStart = (juce::int64) (loopStartBeat.load() * 60.0 / tempo * sr);
                const auto loopEnd   = (juce::int64) (loopEndBeat.load()   * 60.0 / tempo * sr);

                if (loopEnd > loopStart)
                {
                    if (pos >= loopEnd)
                    {
                        pos = loopStart;
                        for (auto& t : tracks)
                            t->requestAllNotesOff();
                    }

                    seg = (int) juce::jmin ((juce::int64) seg, loopEnd - pos);
                }
            }

            seg = juce::jmax (1, seg);

            segLive.clear();
            segLive.addEvents (liveMidi, segOffset, seg, -segOffset);

            const double segBeat = (double) pos / sr * tempo / 60.0;

            for (auto& t : tracks)
            {
                scratch.clear (0, seg);
                t->render (scratch, seg, pos, isPlaying, tempo, t.get() == liveTrack ? &segLive : nullptr);

                float gl = 0.0f, gr = 0.0f;
                const bool audible = ! t->mute.load() && (! anySolo || t->solo.load());

                if (audible)
                {
                    const float effDb = t->effectiveVolumeDb (segBeat);
                    const float g = juce::Decibels::decibelsToGain (effDb, kMinDb);
                    const float angle = (t->pan.load() + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                    gl = g * std::cos (angle) * juce::MathConstants<float>::sqrt2;
                    gr = g * std::sin (angle) * juce::MathConstants<float>::sqrt2;
                }

                scratch.applyGainRamp (0, 0, seg, t->lastGainL, gl);
                scratch.applyGainRamp (1, 0, seg, t->lastGainR, gr);
                t->lastGainL = gl;
                t->lastGainR = gr;

                const float pl = scratch.getMagnitude (0, 0, seg);
                const float pr = scratch.getMagnitude (1, 0, seg);
                if (pl > t->peakL.load()) t->peakL.store (pl);
                if (pr > t->peakR.load()) t->peakR.store (pr);

                masterBuf.addFrom (0, segOffset, scratch, 0, 0, seg);
                masterBuf.addFrom (1, segOffset, scratch, 1, 0, seg);
            }

            if (isPlaying && metronomeOn.load() && ! offlineRendering)
                renderMetronome (segOffset, seg, pos, sr, tempo);

            if (isPlaying)
                pos += seg;

            segOffset += seg;
            remaining -= seg;
        }

        if (isPlaying)
            positionSamples.store (pos);

        // --- master gain & limiter
        const float mg = juce::Decibels::decibelsToGain (masterDb.load(), kMinDb);
        masterBuf.applyGainRamp (0, 0, n, lastMasterGain, mg);
        masterBuf.applyGainRamp (1, 0, n, lastMasterGain, mg);
        lastMasterGain = mg;

        float* leftW  = masterBuf.getWritePointer (0);
        float* rightW = masterBuf.getWritePointer (1);

        if (masterLimiterOn.load())
        {
            for (int i = 0; i < n; ++i)
                applyMasterLimiter (leftW[i], rightW[i]);
        }

        const float ml = masterBuf.getMagnitude (0, 0, n);
        const float mr = masterBuf.getMagnitude (1, 0, n);
        if (ml > masterPeakL.load()) masterPeakL.store (ml);
        if (mr > masterPeakR.load()) masterPeakR.store (mr);

        const float* left  = masterBuf.getReadPointer (0);
        const float* right = masterBuf.getReadPointer (1);

        for (int ch = 0; ch < numOutputs; ++ch)
        {
            float* dest = outputs[ch];
            if (dest == nullptr)
                continue;

            dest += outOffset;

            if (numOutputs == 1)
            {
                for (int i = 0; i < n; ++i)
                    dest[i] = juce::jlimit (-1.0f, 1.0f, (left[i] + right[i]) * 0.5f);
            }
            else
            {
                const float* src = ch == 0 ? left : (ch == 1 ? right : nullptr);
                if (src != nullptr)
                    for (int i = 0; i < n; ++i)
                        dest[i] = juce::jlimit (-1.0f, 1.0f, src[i]);
            }
        }
    }

    void AudioEngine::renderMetronome (int offset, int n, juce::int64 pos, double sr, double tempo)
    {
        const double beatsPerSample = tempo / 60.0 / sr;
        const double beat0 = (double) pos * beatsPerSample;
        const int clickLen = (int) (0.03 * sr);
        const int bar = juce::jmax (1, beatsPerBar.load());

        double nextBeat = std::ceil (beat0 - 1.0e-6);
        int nextOffset = (int) std::floor ((nextBeat - beat0) / beatsPerSample);

        float* l = masterBuf.getWritePointer (0, offset);
        float* r = masterBuf.getWritePointer (1, offset);

        for (int i = 0; i < n; ++i)
        {
            if (i == nextOffset)
            {
                clickPos = 0;
                clickFreq = (((juce::int64) nextBeat) % bar == 0) ? 1550.0f : 1020.0f;
                nextBeat += 1.0;
                nextOffset = (int) std::floor ((nextBeat - beat0) / beatsPerSample);
            }

            if (clickPos < clickLen)
            {
                const float env = 1.0f - (float) clickPos / (float) clickLen;
                const float s = std::sin (juce::MathConstants<float>::twoPi * clickFreq * (float) clickPos / (float) sr)
                                * env * env * 0.35f;
                l[i] += s;
                r[i] += s;
                ++clickPos;
            }
        }
    }

    // ---------------------------------------------------------------------------------------------
    //  Offline Mixdown & Stems Export
    // ---------------------------------------------------------------------------------------------

    juce::String AudioEngine::extensionForFormat (ExportFormat format)
    {
        switch (format)
        {
            case ExportFormat::flac24: return "flac";
            case ExportFormat::ogg:    return "ogg";
            case ExportFormat::wav16:
            case ExportFormat::wav24:
            case ExportFormat::wav32f:
            default:                   return "wav";
        }
    }

    std::unique_ptr<juce::AudioFormatWriter> AudioEngine::createFormatWriter (
        std::unique_ptr<juce::FileOutputStream>& stream, double sr, ExportFormat format)
    {
        switch (format)
        {
            case ExportFormat::wav16:
            {
                juce::WavAudioFormat wav;
                return std::unique_ptr<juce::AudioFormatWriter> (
                    wav.createWriterFor (stream.get(), sr, 2, 16, {}, 0));
            }
            case ExportFormat::wav32f:
            {
                juce::WavAudioFormat wav;
                return std::unique_ptr<juce::AudioFormatWriter> (
                    wav.createWriterFor (stream.get(), sr, 2, 32, {}, 0));
            }
            case ExportFormat::flac24:
            {
                juce::FlacAudioFormat flac;
                return std::unique_ptr<juce::AudioFormatWriter> (
                    flac.createWriterFor (stream.get(), sr, 2, 24, {}, 5));
            }
            case ExportFormat::ogg:
            {
                juce::OggVorbisAudioFormat ogg;
                return std::unique_ptr<juce::AudioFormatWriter> (
                    ogg.createWriterFor (stream.get(), sr, 2, 16, {}, 8));
            }
            case ExportFormat::wav24:
            default:
            {
                juce::WavAudioFormat wav;
                return std::unique_ptr<juce::AudioFormatWriter> (
                    wav.createWriterFor (stream.get(), sr, 2, 24, {}, 0));
            }
        }
    }

    bool AudioEngine::renderToFile (const juce::File& file, double startBeat, double endBeat,
                                    ExportFormat format, juce::String& error)
    {
        if (endBeat <= startBeat)
        {
            error = "Nothing to export - the selected range is empty.";
            return false;
        }

        if (recording.load())
            stopRecording();
        playing = false;

        const juce::ScopedLock sl (lock);

        const double sr = sampleRate.load();
        const double tempo = bpm.load();

        file.deleteFile();
        auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());
        if (stream == nullptr)
        {
            error = "Could not write to " + file.getFullPathName();
            return false;
        }

        auto writer = createFormatWriter (stream, sr, format);
        if (writer == nullptr)
        {
            error = "Could not create the audio format writer.";
            return false;
        }

        stream.release();

        const auto savedPos = positionSamples.load();
        offlineRendering = true;
        positionSamples = (juce::int64) (startBeat * 60.0 / tempo * sr);

        for (auto& t : tracks)
            t->resetFxTails();

        const auto total = (juce::int64) ((endBeat - startBeat) * 60.0 / tempo * sr);
        juce::AudioBuffer<float> block (2, maxBlock);
        juce::int64 done = 0;

        playing = true;

        while (done < total)
        {
            const int n = (int) juce::jmin ((juce::int64) maxBlock, total - done);
            block.clear();
            float* outs[2] = { block.getWritePointer (0), block.getWritePointer (1) };
            renderChunk (outs, 2, 0, n, false);
            writer->writeFromAudioSampleBuffer (block, 0, n);
            done += n;
        }

        playing = false;
        offlineRendering = false;
        positionSamples = savedPos;

        for (auto& t : tracks)
            t->resetFxTails();

        writer.reset();
        return true;
    }

    bool AudioEngine::exportStems (const juce::File& directory, double startBeat, double endBeat,
                                   ExportFormat format, int& exportedCount, juce::String& error)
    {
        exportedCount = 0;

        if (endBeat <= startBeat)
        {
            error = "Nothing to export - the project is empty.";
            return false;
        }

        directory.createDirectory();
        if (! directory.isDirectory())
        {
            error = "Could not create stems folder: " + directory.getFullPathName();
            return false;
        }

        stopTransport();

        // Save current solo states
        std::vector<bool> savedSolo (tracks.size(), false);
        std::vector<bool> savedMute (tracks.size(), false);
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            savedSolo[i] = tracks[i]->solo.load();
            savedMute[i] = tracks[i]->mute.load();
        }

        const juce::String ext = extensionForFormat (format);

        for (size_t i = 0; i < tracks.size(); ++i)
        {
            if (savedMute[i] || tracks[i]->clips.empty())
                continue;

            for (size_t j = 0; j < tracks.size(); ++j)
            {
                tracks[j]->solo = (j == i);
                tracks[j]->mute = false;
            }

            const juce::String stemName = juce::String::formatted ("%02d_", (int) i + 1)
                                        + juce::File::createLegalFileName (tracks[i]->name)
                                        + "." + ext;
            const auto stemFile = directory.getChildFile (stemName);

            if (! renderToFile (stemFile, startBeat, endBeat, format, error))
            {
                for (size_t j = 0; j < tracks.size(); ++j)
                {
                    tracks[j]->solo = savedSolo[j];
                    tracks[j]->mute = savedMute[j];
                }
                return false;
            }

            ++exportedCount;
        }

        for (size_t j = 0; j < tracks.size(); ++j)
        {
            tracks[j]->solo = savedSolo[j];
            tracks[j]->mute = savedMute[j];
        }

        if (exportedCount == 0)
        {
            error = "No unmuted tracks with clips were found to export.";
            return false;
        }

        return true;
    }

    // ---------------------------------------------------------------------------------------------
    //  Project Serialization (.nux v2 XML + Undo Snapshots) & Built-in Demo Song
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::newProject()
    {
        stopTransport();
        clearUndoHistory();

        std::vector<std::unique_ptr<Track>> removed;
        clearTracks (removed);
        removed.clear();
        markers.clear();

        bpm = 120.0;
        beatsPerBar = 4;
        masterDb = 0.0f;
        masterLimiterOn = true;
        loopEnabled = false;
        loopStartBeat = 0.0;
        loopEndBeat = 16.0;
        positionSamples = 0;
        currentProjectFile = juce::File();

        addDrumTrack();
        addTrack (Track::Type::instrument, "Synth 1");
        addTrack (Track::Type::audio, "Audio 1");
        sendChangeMessage();
    }

    void AudioEngine::loadDemoProject()
    {
        stopTransport();
        clearUndoHistory();

        std::vector<std::unique_ptr<Track>> removed;
        clearTracks (removed);
        removed.clear();
        markers.clear();

        bpm = 124.0;
        beatsPerBar = 4;
        masterDb = -1.0f;
        masterLimiterOn = true;
        loopEnabled = true;
        loopStartBeat = 0.0;
        loopEndBeat = 32.0; // 8 bars
        positionSamples = 0;
        currentProjectFile = juce::File();

        markers.push_back ({ 0.0,  "INTRO",  juce::Colour (0xff7c5cff) });
        markers.push_back ({ 8.0,  "GROOVE", juce::Colour (0xff2de2a6) });
        markers.push_back ({ 16.0, "DROP",   juce::Colour (0xffff6b9d) });
        markers.push_back ({ 24.0, "OUTRO",  juce::Colour (0xffffb454) });

        // 1. Drums (808 Studio Kit)
        if (auto* drums = addTrack (Track::Type::instrument, "808 Studio Drums"))
        {
            drums->colour = trackColour (0);
            drums->synthParams.applyPreset (7);
            drums->volumeDb   = -1.5f;
            drums->driveDb    = 3.0f;
            drums->compAmount = 0.40f;
            drums->reverbMix  = 0.10f;
            drums->stepPattern.loadPreset (1, true);

            for (int barPair = 0; barPair < 4; ++barPair)
            {
                if (auto clip = commitStepPatternToClip (*drums, (double) barPair * 8.0, 2))
                {
                    clip->name = (barPair >= 2) ? "Drop Beat" : "Main Groove";
                    if (barPair >= 2)
                    {
                        // Extra snare roll on Drop
                        clip->notes.push_back ({ 38, 7.50, 0.22, 0.72f, false });
                        clip->notes.push_back ({ 38, 7.75, 0.22, 0.88f, false });
                    }
                }
            }
        }

        // 2. Deep Sub Bass (F minor -> Db -> Eb -> C)
        if (auto* bass = addTrack (Track::Type::instrument, "Deep Sub Bass"))
        {
            bass->colour = trackColour (1);
            bass->synthParams.applyPreset (1);
            bass->volumeDb   = -2.5f;
            bass->driveDb    = 4.0f;
            bass->compAmount = 0.45f;

            if (auto clip = addMidiClip (*bass, 0.0, 32.0))
            {
                clip->name = "Sub Bassline";
                const int roots[4] = { 41, 37, 39, 36 }; // F2, Db2, Eb2, C2
                for (int rep = 0; rep < 2; ++rep)
                {
                    for (int bar = 0; bar < 4; ++bar)
                    {
                        const double b0 = (double) (rep * 16 + bar * 4);
                        const int rNote = roots[bar];
                        for (int eighth = 0; eighth < 8; ++eighth)
                        {
                            MidiNote mn;
                            mn.note = (eighth == 7) ? (rNote + 12) : rNote;
                            mn.startBeat = b0 + (double) eighth * 0.5;
                            mn.lengthBeats = 0.38;
                            mn.velocity = (eighth % 2 == 0) ? 0.88f : 0.68f;
                            clip->notes.push_back (mn);
                        }
                    }
                }
            }
        }

        // 3. Warm SuperSaw Chords (with volume automation swell!)
        if (auto* chords = addTrack (Track::Type::instrument, "SuperSaw Chords"))
        {
            chords->colour = trackColour (2);
            chords->synthParams.applyPreset (0);
            chords->volumeDb  = -5.5f;
            chords->pan       = -0.12f;
            chords->reverbMix = 0.36f;
            chords->delayMix  = 0.14f;

            chords->setAutomationPoint (0.0,  -11.0f);
            chords->setAutomationPoint (8.0,  -5.5f);
            chords->setAutomationPoint (16.0, -3.5f);
            chords->setAutomationPoint (32.0, -7.0f);

            if (auto clip = addMidiClip (*chords, 0.0, 32.0))
            {
                clip->name = "Neon Pad Chords";
                const int voicings[4][4] =
                {
                    { 53, 56, 60, 63 }, // Fm7
                    { 49, 53, 56, 60 }, // Dbmaj7
                    { 51, 55, 58, 63 }, // Eb6
                    { 48, 52, 55, 60 }  // C
                };

                for (int rep = 0; rep < 2; ++rep)
                {
                    for (int bar = 0; bar < 4; ++bar)
                    {
                        const double b0 = (double) (rep * 16 + bar * 4);
                        for (int v = 0; v < 4; ++v)
                            clip->notes.push_back ({ voicings[bar][v], b0, 3.85, 0.72f, false });
                    }
                }
            }
        }

        // 4. Neon Pluck Arp (stereo ping-pong delay + shimmer)
        if (auto* lead = addTrack (Track::Type::instrument, "Neon Pluck Arp"))
        {
            lead->colour = trackColour (4);
            lead->synthParams.applyPreset (3);
            lead->volumeDb  = -4.5f;
            lead->pan       = 0.16f;
            lead->delayMix  = 0.34f;
            lead->reverbMix = 0.28f;

            if (auto clip = addMidiClip (*lead, 8.0, 24.0))
            {
                clip->name = "Horizon Arp";
                const int arpNotes[8] = { 65, 68, 72, 77, 75, 72, 68, 72 };
                for (int i = 0; i < 48; ++i)
                {
                    MidiNote mn;
                    mn.note = arpNotes[i % 8];
                    mn.startBeat = (double) i * 0.5;
                    mn.lengthBeats = 0.35;
                    mn.velocity = (i % 4 == 0) ? 0.85f : 0.64f;
                    clip->notes.push_back (mn);
                }
            }
        }

        // 5. Audio Track ready for vocals / samples
        if (auto* vox = addTrack (Track::Type::audio, "Vocals / Samples"))
        {
            vox->colour = trackColour (3);
            vox->reverbMix = 0.18f;
        }

        sendChangeMessage();
    }

    std::unique_ptr<juce::XmlElement> AudioEngine::serializeStateToXml (const juce::File& baseDir,
                                                                        bool includePluginBinary) const
    {
        auto root = std::make_unique<juce::XmlElement> ("NUXPROJECT");
        root->setAttribute ("version", 2);
        root->setAttribute ("bpm", bpm.load());
        root->setAttribute ("beatsPerBar", beatsPerBar.load());
        root->setAttribute ("masterDb", (double) masterDb.load());
        root->setAttribute ("masterLimiter", masterLimiterOn.load() ? 1 : 0);
        root->setAttribute ("loopEnabled", loopEnabled.load() ? 1 : 0);
        root->setAttribute ("loopStart", loopStartBeat.load());
        root->setAttribute ("loopEnd", loopEndBeat.load());
        root->setAttribute ("metronome", metronomeOn.load() ? 1 : 0);

        for (const auto& mk : markers)
        {
            auto* mx = root->createNewChildElement ("MARKER");
            mx->setAttribute ("beat", mk.beat);
            mx->setAttribute ("name", mk.name);
            mx->setAttribute ("colour", mk.colour.toString());
        }

        for (auto& t : tracks)
        {
            auto* tx = root->createNewChildElement ("TRACK");
            tx->setAttribute ("type", t->type == Track::Type::audio ? "audio" : "instrument");
            tx->setAttribute ("name", t->name);
            tx->setAttribute ("colour", t->colour.toString());
            tx->setAttribute ("volumeDb", (double) t->volumeDb.load());
            tx->setAttribute ("pan", (double) t->pan.load());
            tx->setAttribute ("mute", t->mute.load() ? 1 : 0);
            tx->setAttribute ("solo", t->solo.load() ? 1 : 0);
            tx->setAttribute ("eqLow", (double) t->eqLow.load());
            tx->setAttribute ("eqMid", (double) t->eqMid.load());
            tx->setAttribute ("eqHigh", (double) t->eqHigh.load());
            tx->setAttribute ("driveDb", (double) t->driveDb.load());
            tx->setAttribute ("compAmount", (double) t->compAmount.load());
            tx->setAttribute ("delayMix", (double) t->delayMix.load());
            tx->setAttribute ("reverbMix", (double) t->reverbMix.load());
            tx->setAttribute ("autoEnabled", t->automationEnabled.load() ? 1 : 0);
            tx->setAttribute ("showAuto", t->showAutomation ? 1 : 0);

            // Synth parameters
            tx->setAttribute ("synthMode",   t->synthParams.mode.load());
            tx->setAttribute ("synthPreset", t->synthParams.presetIndex.load());
            tx->setAttribute ("waveform",    t->synthParams.waveform.load());
            tx->setAttribute ("detune",      (double) t->synthParams.detune.load());
            tx->setAttribute ("subLevel",    (double) t->synthParams.subLevel.load());
            tx->setAttribute ("noiseLevel",  (double) t->synthParams.noiseLevel.load());
            tx->setAttribute ("filterType",  t->synthParams.filterType.load());
            tx->setAttribute ("cutoffHz",    (double) t->synthParams.cutoffHz.load());
            tx->setAttribute ("resonance",   (double) t->synthParams.resonance.load());
            tx->setAttribute ("filterEnv",   (double) t->synthParams.filterEnvAmt.load());
            tx->setAttribute ("attack",      (double) t->synthParams.attack.load());
            tx->setAttribute ("decay",       (double) t->synthParams.decay.load());
            tx->setAttribute ("sustain",     (double) t->synthParams.sustain.load());
            tx->setAttribute ("release",     (double) t->synthParams.release.load());

            // Automation points
            for (const auto& pt : t->automation)
            {
                auto* ax = tx->createNewChildElement ("AUTO");
                ax->setAttribute ("b", pt.beat);
                ax->setAttribute ("db", (double) pt.valueDb);
            }

            // Step sequencer pattern
            {
                auto* sx = tx->createNewChildElement ("STEPSEQ");
                sx->setAttribute ("steps", t->stepPattern.numSteps);
                sx->setAttribute ("swing", (double) t->stepPattern.swing);
                sx->setAttribute ("live", t->stepPattern.livePlay ? 1 : 0);
                for (int r = 0; r < StepPattern::kNumRows; ++r)
                {
                    auto* rx = sx->createNewChildElement ("ROW");
                    rx->setAttribute ("pitch", t->stepPattern.pitches[(size_t) r]);
                    juce::String vals;
                    for (int s = 0; s < StepPattern::kMaxSteps; ++s)
                    {
                        if (s > 0) vals << ",";
                        vals << juce::String (t->stepPattern.grid[(size_t) r][(size_t) s], 2);
                    }
                    rx->setAttribute ("v", vals);
                }
            }

            // Clips
            for (auto& c : t->clips)
            {
                auto* cx = tx->createNewChildElement ("CLIP");
                cx->setAttribute ("type", c->type == Clip::Type::audio ? "audio" : "midi");
                cx->setAttribute ("name", c->name);
                cx->setAttribute ("colour", c->colour.toString());
                cx->setAttribute ("start", c->startBeat);
                cx->setAttribute ("muted", c->muted ? 1 : 0);
                cx->setAttribute ("gainDb", (double) c->gainDb);
                cx->setAttribute ("fadeIn", c->fadeInBeats);
                cx->setAttribute ("fadeOut", c->fadeOutBeats);
                cx->setAttribute ("pitch", c->pitchSemitones);
                cx->setAttribute ("rev", c->reversed ? 1 : 0);

                if (c->type == Clip::Type::audio)
                {
                    cx->setAttribute ("file", c->file.getFullPathName());
                    if (baseDir != juce::File())
                        cx->setAttribute ("relFile", c->file.getRelativePathFrom (baseDir));
                    cx->setAttribute ("offset", c->offsetSeconds);
                    cx->setAttribute ("length", c->lengthSeconds);
                }
                else
                {
                    cx->setAttribute ("length", c->midiLengthBeats);
                    cx->setAttribute ("loopMidi", c->loopMidi ? 1 : 0);

                    for (auto& n : c->notes)
                    {
                        auto* nx = cx->createNewChildElement ("NOTE");
                        nx->setAttribute ("n", n.note);
                        nx->setAttribute ("s", n.startBeat);
                        nx->setAttribute ("l", n.lengthBeats);
                        nx->setAttribute ("v", (double) n.velocity);
                    }
                }
            }

            if (includePluginBinary)
            {
                auto saveSlot = [&] (Track::PluginSlot slot, const char* tagName)
                {
                    if (auto* p = t->getPlugin (slot))
                    {
                        auto* slotEl = tx->createNewChildElement (tagName);
                        if (auto desc = t->getPluginDescription (slot).createXml())
                            slotEl->addChildElement (desc.release());

                        juce::MemoryBlock state;
                        p->getStateInformation (state);
                        slotEl->createNewChildElement ("STATE")->addTextElement (state.toBase64Encoding());
                    }
                };

                saveSlot (Track::PluginSlot::instrument, "PLUGINSLOT");
                saveSlot (Track::PluginSlot::effect, "FXPLUGINSLOT");
            }
        }

        return root;
    }

    juce::Result AudioEngine::restoreStateFromXml (const juce::XmlElement& xml, const juce::File& baseDir,
                                                   bool loadPlugins)
    {
        if (! xml.hasTagName ("NUXPROJECT"))
            return juce::Result::fail ("This is not a valid nux project file.");

        std::vector<std::unique_ptr<Track>> removed;
        clearTracks (removed);
        removed.clear();
        markers.clear();

        bpm             = xml.getDoubleAttribute ("bpm", 120.0);
        beatsPerBar     = juce::jlimit (1, 16, xml.getIntAttribute ("beatsPerBar", 4));
        masterDb        = (float) xml.getDoubleAttribute ("masterDb", 0.0);
        masterLimiterOn = xml.getBoolAttribute ("masterLimiter", true);
        loopEnabled     = xml.getBoolAttribute ("loopEnabled", false);
        loopStartBeat   = xml.getDoubleAttribute ("loopStart", 0.0);
        loopEndBeat     = xml.getDoubleAttribute ("loopEnd", 16.0);
        metronomeOn     = xml.getBoolAttribute ("metronome", false);

        for (auto* mx : xml.getChildWithTagNameIterator ("MARKER"))
        {
            Marker mk;
            mk.beat   = mx->getDoubleAttribute ("beat", 0.0);
            mk.name   = mx->getStringAttribute ("name", "Marker");
            mk.colour = juce::Colour::fromString (mx->getStringAttribute ("colour", "ff7c5cff"));
            markers.push_back (mk);
        }

        juce::StringArray missing;

        for (auto* tx : xml.getChildWithTagNameIterator ("TRACK"))
        {
            const auto type = tx->getStringAttribute ("type") == "audio" ? Track::Type::audio : Track::Type::instrument;
            auto track = std::make_unique<Track> (type, tx->getStringAttribute ("name", "Track"),
                                                  juce::Colour::fromString (tx->getStringAttribute ("colour", "ff7c5cff")));
            track->prepare (sampleRate.load(), maxBlock);
            track->volumeDb          = (float) tx->getDoubleAttribute ("volumeDb", 0.0);
            track->pan               = (float) tx->getDoubleAttribute ("pan", 0.0);
            track->mute              = tx->getBoolAttribute ("mute", false);
            track->solo              = tx->getBoolAttribute ("solo", false);
            track->eqLow             = (float) tx->getDoubleAttribute ("eqLow", 0.0);
            track->eqMid             = (float) tx->getDoubleAttribute ("eqMid", 0.0);
            track->eqHigh            = (float) tx->getDoubleAttribute ("eqHigh", 0.0);
            track->driveDb           = (float) tx->getDoubleAttribute ("driveDb", 0.0);
            track->compAmount        = (float) tx->getDoubleAttribute ("compAmount", 0.0);
            track->delayMix          = (float) tx->getDoubleAttribute ("delayMix", 0.0);
            track->reverbMix         = (float) tx->getDoubleAttribute ("reverbMix", 0.0);
            track->automationEnabled = tx->getBoolAttribute ("autoEnabled", true);
            track->showAutomation    = tx->getBoolAttribute ("showAuto", false);

            track->synthParams.mode         = tx->getIntAttribute ("synthMode", 0);
            track->synthParams.presetIndex  = tx->getIntAttribute ("synthPreset", 0);
            track->synthParams.waveform     = tx->getIntAttribute ("waveform", 4);
            track->synthParams.detune       = (float) tx->getDoubleAttribute ("detune", 0.24);
            track->synthParams.subLevel     = (float) tx->getDoubleAttribute ("subLevel", 0.22);
            track->synthParams.noiseLevel   = (float) tx->getDoubleAttribute ("noiseLevel", 0.0);
            track->synthParams.filterType   = tx->getIntAttribute ("filterType", 0);
            track->synthParams.cutoffHz     = (float) tx->getDoubleAttribute ("cutoffHz", 5200.0);
            track->synthParams.resonance    = (float) tx->getDoubleAttribute ("resonance", 0.22);
            track->synthParams.filterEnvAmt = (float) tx->getDoubleAttribute ("filterEnv", 0.35);
            track->synthParams.attack       = (float) tx->getDoubleAttribute ("attack", 0.008);
            track->synthParams.decay        = (float) tx->getDoubleAttribute ("decay", 0.24);
            track->synthParams.sustain      = (float) tx->getDoubleAttribute ("sustain", 0.68);
            track->synthParams.release      = (float) tx->getDoubleAttribute ("release", 0.30);

            for (auto* ax : tx->getChildWithTagNameIterator ("AUTO"))
                track->automation.push_back ({ ax->getDoubleAttribute ("b", 0.0),
                                               (float) ax->getDoubleAttribute ("db", 0.0) });

            if (auto* sx = tx->getChildByName ("STEPSEQ"))
            {
                track->stepPattern.numSteps = juce::jlimit (1, StepPattern::kMaxSteps, sx->getIntAttribute ("steps", 16));
                track->stepPattern.swing    = (float) sx->getDoubleAttribute ("swing", 0.0);
                track->stepPattern.livePlay = sx->getBoolAttribute ("live", false);

                int r = 0;
                for (auto* rx : sx->getChildWithTagNameIterator ("ROW"))
                {
                    if (r >= StepPattern::kNumRows)
                        break;
                    track->stepPattern.pitches[(size_t) r] = rx->getIntAttribute ("pitch", 36);
                    juce::StringArray toks;
                    toks.addTokens (rx->getStringAttribute ("v"), ",", {});
                    for (int s = 0; s < juce::jmin ((int) toks.size(), StepPattern::kMaxSteps); ++s)
                        track->stepPattern.grid[(size_t) r][(size_t) s] = toks[s].getFloatValue();
                    ++r;
                }
            }

            for (auto* cx : tx->getChildWithTagNameIterator ("CLIP"))
            {
                auto clip = std::make_shared<Clip>();
                clip->name           = cx->getStringAttribute ("name");
                clip->colour         = cx->hasAttribute ("colour")
                                         ? juce::Colour::fromString (cx->getStringAttribute ("colour"))
                                         : track->colour;
                clip->startBeat      = cx->getDoubleAttribute ("start");
                clip->muted          = cx->getBoolAttribute ("muted", false);
                clip->gainDb         = (float) cx->getDoubleAttribute ("gainDb", 0.0);
                clip->fadeInBeats    = cx->getDoubleAttribute ("fadeIn", 0.0);
                clip->fadeOutBeats   = cx->getDoubleAttribute ("fadeOut", 0.0);
                clip->pitchSemitones = cx->getIntAttribute ("pitch", 0);
                clip->reversed       = cx->getBoolAttribute ("rev", false);

                if (cx->getStringAttribute ("type") == "audio")
                {
                    clip->type = Clip::Type::audio;
                    juce::File f;
                    const auto rel = cx->getStringAttribute ("relFile");
                    if (baseDir != juce::File() && rel.isNotEmpty())
                        f = baseDir.getChildFile (rel);
                    if (! f.existsAsFile())
                        f = juce::File (cx->getStringAttribute ("file"));

                    clip->file = f;
                    auto pooled = audioPool.find (f.getFullPathName());
                    clip->audio = (pooled != audioPool.end()) ? pooled->second
                                                              : (f.existsAsFile() ? loadAudioData (f) : nullptr);

                    if (clip->audio == nullptr)
                    {
                        missing.add (f.getFileName());
                        continue;
                    }

                    clip->offsetSeconds = cx->getDoubleAttribute ("offset");
                    clip->lengthSeconds = cx->getDoubleAttribute ("length", clip->audio->getDurationSeconds());
                }
                else
                {
                    clip->type = Clip::Type::midi;
                    clip->midiLengthBeats = cx->getDoubleAttribute ("length", 4.0);
                    clip->loopMidi = cx->getBoolAttribute ("loopMidi", false);

                    for (auto* nx : cx->getChildWithTagNameIterator ("NOTE"))
                    {
                        MidiNote n;
                        n.note        = nx->getIntAttribute ("n", 60);
                        n.startBeat   = nx->getDoubleAttribute ("s");
                        n.lengthBeats = nx->getDoubleAttribute ("l", 1.0);
                        n.velocity    = (float) nx->getDoubleAttribute ("v", 0.8);
                        clip->notes.push_back (n);
                    }
                }

                track->clips.push_back (clip);
            }

            if (loadPlugins)
            {
                auto loadSlot = [&] (const char* tagName, Track::PluginSlot defaultSlot)
                {
                    if (auto* slotEl = tx->getChildByName (tagName))
                    {
                        juce::PluginDescription desc;
                        if (auto* dx = slotEl->getChildByName ("PLUGIN"))
                            if (desc.loadFromXml (*dx))
                            {
                                juce::String err;
                                if (auto instance = pluginFormats.createPluginInstance (desc, sampleRate.load(), maxBlock, err))
                                {
                                    if (auto* st = slotEl->getChildByName ("STATE"))
                                    {
                                        juce::MemoryBlock mb;
                                        if (mb.fromBase64Encoding (st->getAllSubText()))
                                            instance->setStateInformation (mb.getData(), (int) mb.getSize());
                                    }
                                    const auto actualSlot = (defaultSlot == Track::PluginSlot::instrument && ! desc.isInstrument)
                                                              ? Track::PluginSlot::effect
                                                              : defaultSlot;
                                    track->setPlugin (actualSlot, std::move (instance), desc);
                                }
                                else
                                {
                                    missing.add (desc.name + " (plugin)");
                                }
                            }
                    }
                };

                loadSlot ("PLUGINSLOT", Track::PluginSlot::instrument);
                loadSlot ("FXPLUGINSLOT", Track::PluginSlot::effect);
            }

            const juce::ScopedLock sl (lock);
            tracks.push_back (std::move (track));
        }

        if (missing.size() > 0)
            return juce::Result::fail ("Project loaded, but some items were missing:\n" + missing.joinIntoString ("\n"));

        return juce::Result::ok();
    }

    bool AudioEngine::saveProject (const juce::File& file)
    {
        auto root = serializeStateToXml (file.getParentDirectory(), true);
        if (root == nullptr || ! root->writeTo (file))
            return false;

        currentProjectFile = file;
        return true;
    }

    juce::Result AudioEngine::loadProject (const juce::File& file)
    {
        auto xml = juce::parseXML (file);
        if (xml == nullptr || ! xml->hasTagName ("NUXPROJECT"))
            return juce::Result::fail ("This is not a valid nux project file.");

        stopTransport();
        clearUndoHistory();
        positionSamples = 0;

        auto res = restoreStateFromXml (*xml, file.getParentDirectory(), true);
        currentProjectFile = file;
        sendChangeMessage();
        return res;
    }
}
