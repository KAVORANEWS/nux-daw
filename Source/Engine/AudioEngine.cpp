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

    void AudioEngine::initialise()
    {
        juce::PropertiesFile::Options opts;
        opts.applicationName     = "nux";
        opts.filenameSuffix      = ".settings";
        opts.osxLibrarySubFolder = "Application Support";
        opts.folderName          = "nux";
        opts.commonToAllUsers    = false;
        props.setStorageParameters (opts);

        auto* user = props.getUserSettings();

        std::unique_ptr<juce::XmlElement> savedDevice = user->getXmlValue ("audioDeviceState");

        if (auto plugins = user->getXmlValue ("knownPlugins"))
            knownPlugins.recreateFromXml (*plugins);

        knownPlugins.addChangeListener (this);

        recordThread.startThread();

        deviceManager.initialise (2, 2, savedDevice.get(), true);
        deviceManager.addAudioCallback (this);
        deviceManager.addMidiInputDeviceCallback ({}, this);

        for (auto& dev : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (dev.identifier, true);
    }

    void AudioEngine::shutdown()
    {
        if (shutDown)
            return;

        shutDown = true;
        stopTransport();

        deviceManager.removeAudioCallback (this);
        deviceManager.removeMidiInputDeviceCallback ({}, this);
        knownPlugins.removeChangeListener (this);

        if (auto* user = props.getUserSettings())
        {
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

    void AudioEngine::prepareEngine (double sr, int blockSize)
    {
        const juce::ScopedLock sl (lock);

        sampleRate = sr;
        maxBlock = juce::jmax (64, blockSize);

        masterBuf.setSize (2, maxBlock);
        scratch.setSize (2, maxBlock);
        liveMidi.ensureSize (4096);
        segLive.ensureSize (4096);
        midiCollector.reset (sr);

        for (auto& t : tracks)
            t->prepare (sr, maxBlock);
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
    //  Tracks
    // ---------------------------------------------------------------------------------------------

    Track* AudioEngine::addTrack (Track::Type type)
    {
        if ((int) tracks.size() >= kMaxTracks)
            return nullptr;

        int count = 1;
        for (auto& t : tracks)
            if (t->type == type)
                ++count;

        const juce::String name = (type == Track::Type::audio ? "Audio " : "Synth ") + juce::String (count);
        auto track = std::make_unique<Track> (type, name, trackColour ((int) tracks.size()));
        track->prepare (sampleRate.load(), maxBlock);
        Track* raw = track.get();

        {
            const juce::ScopedLock sl (lock);
            tracks.push_back (std::move (track));
        }

        sendChangeMessage();
        return raw;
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

            if (liveTrack == t)        liveTrack = nullptr;
            if (midiRecordTrack == t)  midiRecordTrack = nullptr;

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

    // ---------------------------------------------------------------------------------------------
    //  Clips
    // ---------------------------------------------------------------------------------------------

    std::shared_ptr<AudioData> AudioEngine::loadAudioData (const juce::File& file)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));

        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 0x7fffffffLL / 4)
            return nullptr;

        auto data = std::make_shared<AudioData>();
        data->sampleRate = reader->sampleRate;
        data->samples.setSize (juce::jmin (2, (int) reader->numChannels), (int) reader->lengthInSamples);
        reader->read (&data->samples, 0, (int) reader->lengthInSamples, 0, true, true);
        data->buildPeaks();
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
        clip->name = "MIDI";
        clip->colour = t.colour;
        clip->startBeat = juce::jmax (0.0, startBeat);
        clip->midiLengthBeats = lengthBeats;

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

            if (clip->type == Clip::Type::audio)
            {
                const double leftSeconds = leftLen * 60.0 / tempo;
                right->offsetSeconds = clip->offsetSeconds + leftSeconds;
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
        playing = true;
    }

    void AudioEngine::stopTransport()
    {
        if (recording.load())
            stopRecording();

        playing = false;

        const juce::ScopedLock sl (lock);
        for (auto& t : tracks)
            t->requestAllNotesOff();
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
            else if (t.get() == liveTrack)
                armedInstrument = t.get();
        }

        if (armedAudio.empty() && armedInstrument == nullptr)
        {
            errorMessage = "No track is armed for recording.\n\nPress the R button on a track header "
                           "(for MIDI: select the instrument track first).";
            return false;
        }

        if (! armedAudio.empty() && numIn == 0)
        {
            errorMessage = "No audio input is active.\n\nOpen Options > Audio / MIDI Settings and enable an input channel.";
            return false;
        }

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
        }

        recording = true;
        playing = true;
        return true;
    }

    void AudioEngine::stopRecording()
    {
        if (! recording.exchange (false))
            return;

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

        // audio takes: closing the threaded writer flushes everything to disk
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

        // midi take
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
                n.startBeat = it->second.first - recordStartBeat;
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

    juce::String AudioEngine::loadPlugin (Track& t, const juce::PluginDescription& desc)
    {
        juce::String error;
        auto instance = pluginFormats.createPluginInstance (desc, sampleRate.load(), maxBlock, error);

        if (instance == nullptr)
            return error.isEmpty() ? juce::String ("Could not load plugin.") : error;

        t.setPlugin (std::move (instance), desc);
        sendChangeMessage();
        return {};
    }

    void AudioEngine::removePlugin (Track& t)
    {
        t.clearPlugin();
        sendChangeMessage();
    }

    // ---------------------------------------------------------------------------------------------
    //  Audio callback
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

        // stream input to disk for armed audio tracks
        if (recording.load() && playing.load() && inputChannelData != nullptr && numInputChannels > 0)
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
    }

    void AudioEngine::renderChunk (float* const* outputs, int numOutputs, int outOffset, int n, bool useLiveInput)
    {
        masterBuf.clear (0, n);

        const bool isPlaying = playing.load();
        const double sr      = sampleRate.load();
        const double tempo   = bpm.load();
        juce::int64 pos      = positionSamples.load();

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

            for (auto& t : tracks)
            {
                scratch.clear (0, seg);
                t->render (scratch, seg, pos, isPlaying, tempo, t.get() == liveTrack ? &segLive : nullptr);

                float gl = 0.0f, gr = 0.0f;
                const bool audible = ! t->mute.load() && (! anySolo || t->solo.load());

                if (audible)
                {
                    const float g = juce::Decibels::decibelsToGain (t->volumeDb.load(), kMinDb);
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

        // --- master
        const float mg = juce::Decibels::decibelsToGain (masterDb.load(), kMinDb);
        masterBuf.applyGainRamp (0, 0, n, lastMasterGain, mg);
        masterBuf.applyGainRamp (1, 0, n, lastMasterGain, mg);
        lastMasterGain = mg;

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
                clickFreq = (((juce::int64) nextBeat) % bar == 0) ? 1500.0f : 1000.0f;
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
    //  Offline bounce
    // ---------------------------------------------------------------------------------------------

    bool AudioEngine::renderToFile (const juce::File& file, double startBeat, double endBeat, juce::String& error)
    {
        if (endBeat <= startBeat)
        {
            error = "Nothing to export - the project is empty.";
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

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sr, 2, 24, {}, 0));
        if (writer == nullptr)
        {
            error = "Could not create the WAV writer.";
            return false;
        }

        stream.release();

        const auto savedPos = positionSamples.load();
        offlineRendering = true;
        positionSamples = (juce::int64) (startBeat * 60.0 / tempo * sr);

        for (auto& t : tracks)
            t->requestAllNotesOff();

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
            t->requestAllNotesOff();

        writer.reset();
        return true;
    }

    // ---------------------------------------------------------------------------------------------
    //  Project files (.nux = XML)
    // ---------------------------------------------------------------------------------------------

    void AudioEngine::newProject()
    {
        stopTransport();

        std::vector<std::unique_ptr<Track>> removed;
        clearTracks (removed);
        removed.clear();

        bpm = 120.0;
        masterDb = 0.0f;
        loopEnabled = false;
        loopStartBeat = 0.0;
        loopEndBeat = 16.0;
        positionSamples = 0;
        currentProjectFile = juce::File();

        addTrack (Track::Type::instrument);
        addTrack (Track::Type::audio);
        sendChangeMessage();
    }

    bool AudioEngine::saveProject (const juce::File& file)
    {
        juce::XmlElement root ("NUXPROJECT");
        root.setAttribute ("version", 1);
        root.setAttribute ("bpm", bpm.load());
        root.setAttribute ("masterDb", (double) masterDb.load());
        root.setAttribute ("loopEnabled", loopEnabled.load() ? 1 : 0);
        root.setAttribute ("loopStart", loopStartBeat.load());
        root.setAttribute ("loopEnd", loopEndBeat.load());
        root.setAttribute ("metronome", metronomeOn.load() ? 1 : 0);

        const auto dir = file.getParentDirectory();

        for (auto& t : tracks)
        {
            auto* tx = root.createNewChildElement ("TRACK");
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
            tx->setAttribute ("waveform", t->synthParams.waveform.load());

            for (auto& c : t->clips)
            {
                auto* cx = tx->createNewChildElement ("CLIP");
                cx->setAttribute ("type", c->type == Clip::Type::audio ? "audio" : "midi");
                cx->setAttribute ("name", c->name);
                cx->setAttribute ("start", c->startBeat);

                if (c->type == Clip::Type::audio)
                {
                    cx->setAttribute ("file", c->file.getFullPathName());
                    cx->setAttribute ("relFile", c->file.getRelativePathFrom (dir));
                    cx->setAttribute ("offset", c->offsetSeconds);
                    cx->setAttribute ("length", c->lengthSeconds);
                }
                else
                {
                    cx->setAttribute ("length", c->midiLengthBeats);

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

            if (auto* p = t->getPlugin())
            {
                auto* slot = tx->createNewChildElement ("PLUGINSLOT");

                if (auto desc = t->getPluginDescription().createXml())
                    slot->addChildElement (desc.release());

                juce::MemoryBlock state;
                p->getStateInformation (state);
                slot->createNewChildElement ("STATE")->addTextElement (state.toBase64Encoding());
            }
        }

        if (! root.writeTo (file))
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

        std::vector<std::unique_ptr<Track>> removed;
        clearTracks (removed);
        removed.clear();

        bpm = xml->getDoubleAttribute ("bpm", 120.0);
        masterDb = (float) xml->getDoubleAttribute ("masterDb", 0.0);
        loopEnabled = xml->getBoolAttribute ("loopEnabled", false);
        loopStartBeat = xml->getDoubleAttribute ("loopStart", 0.0);
        loopEndBeat = xml->getDoubleAttribute ("loopEnd", 16.0);
        metronomeOn = xml->getBoolAttribute ("metronome", false);
        positionSamples = 0;

        const auto dir = file.getParentDirectory();
        juce::StringArray missing;

        for (auto* tx : xml->getChildWithTagNameIterator ("TRACK"))
        {
            const auto type = tx->getStringAttribute ("type") == "audio" ? Track::Type::audio : Track::Type::instrument;
            auto track = std::make_unique<Track> (type, tx->getStringAttribute ("name", "Track"),
                                                  juce::Colour::fromString (tx->getStringAttribute ("colour", "ff7c5cff")));
            track->prepare (sampleRate.load(), maxBlock);
            track->volumeDb = (float) tx->getDoubleAttribute ("volumeDb", 0.0);
            track->pan      = (float) tx->getDoubleAttribute ("pan", 0.0);
            track->mute     = tx->getBoolAttribute ("mute", false);
            track->solo     = tx->getBoolAttribute ("solo", false);
            track->eqLow    = (float) tx->getDoubleAttribute ("eqLow", 0.0);
            track->eqMid    = (float) tx->getDoubleAttribute ("eqMid", 0.0);
            track->eqHigh   = (float) tx->getDoubleAttribute ("eqHigh", 0.0);
            track->synthParams.waveform = tx->getIntAttribute ("waveform", 1);

            for (auto* cx : tx->getChildWithTagNameIterator ("CLIP"))
            {
                auto clip = std::make_shared<Clip>();
                clip->name = cx->getStringAttribute ("name");
                clip->colour = track->colour;
                clip->startBeat = cx->getDoubleAttribute ("start");

                if (cx->getStringAttribute ("type") == "audio")
                {
                    clip->type = Clip::Type::audio;
                    juce::File f = dir.getChildFile (cx->getStringAttribute ("relFile"));
                    if (! f.existsAsFile())
                        f = juce::File (cx->getStringAttribute ("file"));

                    clip->file = f;
                    clip->audio = f.existsAsFile() ? loadAudioData (f) : nullptr;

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

                    for (auto* nx : cx->getChildWithTagNameIterator ("NOTE"))
                    {
                        MidiNote n;
                        n.note = nx->getIntAttribute ("n", 60);
                        n.startBeat = nx->getDoubleAttribute ("s");
                        n.lengthBeats = nx->getDoubleAttribute ("l", 1.0);
                        n.velocity = (float) nx->getDoubleAttribute ("v", 0.8);
                        clip->notes.push_back (n);
                    }
                }

                track->clips.push_back (clip);
            }

            if (auto* slot = tx->getChildByName ("PLUGINSLOT"))
            {
                juce::PluginDescription desc;

                if (auto* dx = slot->getChildByName ("PLUGIN"))
                    if (desc.loadFromXml (*dx))
                    {
                        juce::String err;
                        if (auto instance = pluginFormats.createPluginInstance (desc, sampleRate.load(), maxBlock, err))
                        {
                            if (auto* st = slot->getChildByName ("STATE"))
                            {
                                juce::MemoryBlock mb;
                                if (mb.fromBase64Encoding (st->getAllSubText()))
                                    instance->setStateInformation (mb.getData(), (int) mb.getSize());
                            }

                            track->setPlugin (std::move (instance), desc);
                        }
                        else
                        {
                            missing.add (desc.name + " (plugin)");
                        }
                    }
            }

            const juce::ScopedLock sl (lock);
            tracks.push_back (std::move (track));
        }

        currentProjectFile = file;
        sendChangeMessage();

        if (missing.size() > 0)
            return juce::Result::fail ("Project loaded, but some items were missing:\n" + missing.joinIntoString ("\n"));

        return juce::Result::ok();
    }
}
