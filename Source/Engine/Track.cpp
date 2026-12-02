#include "Track.h"

namespace nux
{
    Track::Track (Type t, const juce::String& trackName, juce::Colour c)
        : type (t), name (trackName), colour (c)
    {
        for (int i = 0; i < 16; ++i)
            synth.addVoice (new NuxVoice (synthParams));

        synth.addSound (new NuxSound());
        midi.ensureSize (8192);
    }

    Track::~Track() = default;

    void Track::prepare (double sr, int maxBlockSize)
    {
        sampleRate = sr;
        maxBlock   = maxBlockSize;

        synth.setCurrentPlaybackSampleRate (sr);
        pluginBuffer.setSize (8, maxBlockSize);

        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlockSize, 2 };
        lowShelf.prepare (spec);
        midPeak.prepare (spec);
        highShelf.prepare (spec);
        updateEqCoefficients (eqLow.load(), eqMid.load(), eqHigh.load());

        const juce::ScopedLock sl (pluginLock);
        if (plugin != nullptr)
            preparePlugin (*plugin);
    }

    void Track::preparePlugin (juce::AudioPluginInstance& p)
    {
        p.setPlayConfigDetails (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels(), sampleRate, maxBlock);
        p.prepareToPlay (sampleRate, maxBlock);
    }

    void Track::setPlugin (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::PluginDescription& desc)
    {
        if (instance != nullptr)
        {
            instance->enableAllBuses();
            preparePlugin (*instance);
        }

        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock sl (pluginLock);
            old = std::move (plugin);
            plugin = std::move (instance);
            pluginDesc = desc;
        }

        if (old != nullptr)
            old->releaseResources();
    }

    void Track::clearPlugin()
    {
        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock sl (pluginLock);
            old = std::move (plugin);
            pluginDesc = {};
        }

        if (old != nullptr)
            old->releaseResources();
    }

    // -----------------------------------------------------------------------------------------

    void Track::render (juce::AudioBuffer<float>& buf, int n, juce::int64 startSample,
                        bool playing, double bpm, const juce::MidiBuffer* liveMidi)
    {
        midi.clear();

        if (notesOffRequested.exchange (false))
        {
            synth.allNotesOff (0, true);
            midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        }

        if (playing)
        {
            const double beatsPerSample = bpm / 60.0 / sampleRate;
            const double b0 = (double) startSample * beatsPerSample;
            const double b1 = (double) (startSample + n) * beatsPerSample;

            for (auto& c : clips)
            {
                if (c->type == Clip::Type::audio && type == Type::audio)
                    mixAudioClip (*c, buf, n, startSample, bpm);
                else if (c->type == Clip::Type::midi && type == Type::instrument)
                    collectMidi (*c, n, b0, b1);
            }
        }

        if (liveMidi != nullptr && type == Type::instrument)
            midi.addEvents (*liveMidi, 0, n, 0);

        bool pluginIsSource = false;
        {
            const juce::ScopedTryLock tl (pluginLock);
            pluginIsSource = tl.isLocked() && type == Type::instrument && plugin != nullptr && pluginDesc.isInstrument;
        }

        if (type == Type::instrument && ! pluginIsSource)
        {
            synth.renderNextBlock (buf, midi, 0, n);
            midi.clear();
        }

        processPlugin (buf, n);
        applyEq (buf, n);
    }

    void Track::mixAudioClip (const Clip& clip, juce::AudioBuffer<float>& buf, int n,
                              juce::int64 startSample, double bpm)
    {
        if (clip.audio == nullptr || clip.audio->samples.getNumSamples() < 2)
            return;

        const auto& data = *clip.audio;
        const double clipStart = clip.startBeat * 60.0 / bpm * sampleRate;
        const double clipLen   = clip.lengthSeconds * sampleRate;

        if ((double) (startSample + n) <= clipStart || (double) startSample >= clipStart + clipLen)
            return;

        const double ratio   = data.sampleRate / sampleRate;
        const double offset  = clip.offsetSeconds * data.sampleRate;
        const double fade    = juce::jmax (1.0, 0.003 * sampleRate);
        const int srcChans   = data.samples.getNumChannels();
        const int srcLen     = data.samples.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const double rel = (double) (startSample + i) - clipStart;
            if (rel < 0.0 || rel >= clipLen)
                continue;

            const double srcPos = rel * ratio + offset;
            const int idx = (int) srcPos;
            if (idx + 1 >= srcLen)
                break;

            const float frac = (float) (srcPos - (double) idx);
            const float g = (float) juce::jmin (1.0, juce::jmin (rel / fade, (clipLen - rel) / fade));

            for (int ch = 0; ch < 2; ++ch)
            {
                const float* src = data.samples.getReadPointer (juce::jmin (ch, srcChans - 1));
                const float s = src[idx] + frac * (src[idx + 1] - src[idx]);
                buf.addSample (ch, i, s * g);
            }
        }
    }

    void Track::collectMidi (const Clip& clip, int n, double beat0, double beat1)
    {
        const double clipEnd = clip.startBeat + clip.midiLengthBeats;
        if (beat1 <= clip.startBeat || beat0 >= clipEnd)
            return;

        const auto toSample = [&] (double beat)
        {
            return juce::jlimit (0, juce::jmax (0, n - 1), (int) ((beat - beat0) / (beat1 - beat0) * n));
        };

        // note-offs first so a re-triggered note at the same position is cut off properly
        for (const auto& note : clip.notes)
        {
            const double start = clip.startBeat + note.startBeat;
            if (start >= clipEnd)
                continue;

            const double end = juce::jmin (start + note.lengthBeats, clipEnd);
            if (end >= beat0 && end < beat1)
                midi.addEvent (juce::MidiMessage::noteOff (1, note.note), toSample (end));
        }

        for (const auto& note : clip.notes)
        {
            const double start = clip.startBeat + note.startBeat;
            if (start >= clipEnd)
                continue;

            if (start >= beat0 && start < beat1)
                midi.addEvent (juce::MidiMessage::noteOn (1, note.note, note.velocity), toSample (start));
        }
    }

    void Track::processPlugin (juce::AudioBuffer<float>& buf, int n)
    {
        const juce::ScopedTryLock tl (pluginLock);
        if (! tl.isLocked() || plugin == nullptr)
            return;

        const int ins  = plugin->getTotalNumInputChannels();
        const int outs = plugin->getTotalNumOutputChannels();
        const int nch  = juce::jmin (pluginBuffer.getNumChannels(), juce::jmax (2, juce::jmax (ins, outs)));

        pluginBuffer.clear (0, n);
        pluginBuffer.copyFrom (0, 0, buf, 0, 0, n);
        pluginBuffer.copyFrom (1, 0, buf, 1, 0, n);

        juce::AudioBuffer<float> view (pluginBuffer.getArrayOfWritePointers(), nch, n);
        plugin->processBlock (view, midi);

        buf.copyFrom (0, 0, pluginBuffer, 0, 0, n);
        buf.copyFrom (1, 0, pluginBuffer, outs > 1 ? 1 : 0, 0, n);
        midi.clear();
    }

    void Track::updateEqCoefficients (float lo, float mid, float hi)
    {
        using Coeffs = juce::dsp::IIR::Coefficients<float>;
        const auto sr = sampleRate;

        *lowShelf.state  = *Coeffs::makeLowShelf  (sr, 200.0f,  0.707f, juce::Decibels::decibelsToGain (lo));
        *midPeak.state   = *Coeffs::makePeakFilter (sr, 1000.0f, 0.8f,   juce::Decibels::decibelsToGain (mid));
        *highShelf.state = *Coeffs::makeHighShelf (sr, 5000.0f, 0.707f, juce::Decibels::decibelsToGain (hi));

        appliedLo = lo;
        appliedMid = mid;
        appliedHi = hi;
    }

    void Track::applyEq (juce::AudioBuffer<float>& buf, int n)
    {
        const float lo = eqLow.load(), mid = eqMid.load(), hi = eqHigh.load();

        if (std::abs (lo) < 0.05f && std::abs (mid) < 0.05f && std::abs (hi) < 0.05f)
            return;

        if (lo != appliedLo || mid != appliedMid || hi != appliedHi)
            updateEqCoefficients (lo, mid, hi);

        juce::dsp::AudioBlock<float> block (buf);
        auto sub = block.getSubBlock (0, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> ctx (sub);
        lowShelf.process (ctx);
        midPeak.process (ctx);
        highShelf.process (ctx);
    }
}
