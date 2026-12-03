#include "Track.h"

namespace nux
{
    Track::Track (Type t, const juce::String& trackName, juce::Colour c)
        : type (t), name (trackName), colour (c), synth (synthParams)
    {
        for (int i = 0; i < 16; ++i)
            synth.addVoice (new NuxVoice (synthParams));

        synth.addSound (new NuxSound());
        midi.ensureSize (8192);
        fxEmptyMidi.ensureSize (256);

        if (type == Type::instrument)
            stepPattern.setDefaultSynthPitches();
    }

    Track::~Track() = default;

    void Track::prepare (double sr, int maxBlockSize)
    {
        sampleRate = juce::jmax (8000.0, sr);
        maxBlock   = juce::jmax (64, maxBlockSize);

        synth.setCurrentPlaybackSampleRate (sampleRate);
        pluginBuffer.setSize (8, maxBlock);
        wetBuffer.setSize (2, maxBlock);

        const int delaySamples = juce::jmax (4096, (int) std::ceil (sampleRate * 2.5));
        delayLine.setSize (2, delaySamples);
        delayLine.clear();
        delayWritePos = 0;
        delayLpL = 0.0f;
        delayLpR = 0.0f;
        compEnv  = 0.0f;

        reverb.setSampleRate (sampleRate);
        appliedRevMix = -1.0f;

        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 2 };
        lowShelf.prepare (spec);
        midPeak.prepare (spec);
        highShelf.prepare (spec);
        updateEqCoefficients (eqLow.load(), eqMid.load(), eqHigh.load());

        const juce::ScopedLock sl (pluginLock);
        if (instrumentPlugin != nullptr)
            preparePlugin (*instrumentPlugin);
        if (effectPlugin != nullptr)
            preparePlugin (*effectPlugin);
    }

    void Track::resetFxTails()
    {
        delayLine.clear();
        delayLpL = 0.0f;
        delayLpR = 0.0f;
        reverb.reset();
        compEnv = 0.0f;
        requestAllNotesOff();
    }

    void Track::preparePlugin (juce::AudioPluginInstance& p)
    {
        p.setPlayConfigDetails (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels(), sampleRate, maxBlock);
        p.prepareToPlay (sampleRate, maxBlock);
    }

    void Track::setPlugin (PluginSlot slot, std::unique_ptr<juce::AudioPluginInstance> instance,
                           const juce::PluginDescription& desc)
    {
        if (instance != nullptr)
        {
            instance->enableAllBuses();
            preparePlugin (*instance);
        }

        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock sl (pluginLock);
            if (slot == PluginSlot::instrument)
            {
                old = std::move (instrumentPlugin);
                instrumentPlugin = std::move (instance);
                instrumentDesc = desc;
            }
            else
            {
                old = std::move (effectPlugin);
                effectPlugin = std::move (instance);
                effectDesc = desc;
            }
        }

        if (old != nullptr)
            old->releaseResources();
    }

    void Track::clearPlugin (PluginSlot slot)
    {
        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock sl (pluginLock);
            if (slot == PluginSlot::instrument)
            {
                old = std::move (instrumentPlugin);
                instrumentDesc = {};
            }
            else
            {
                old = std::move (effectPlugin);
                effectDesc = {};
            }
        }

        if (old != nullptr)
            old->releaseResources();
    }

    juce::AudioPluginInstance* Track::getPlugin (PluginSlot slot) const
    {
        return slot == PluginSlot::instrument ? instrumentPlugin.get() : effectPlugin.get();
    }

    const juce::PluginDescription& Track::getPluginDescription (PluginSlot slot) const
    {
        return slot == PluginSlot::instrument ? instrumentDesc : effectDesc;
    }

    // -----------------------------------------------------------------------------------------
    //  Automation
    // -----------------------------------------------------------------------------------------

    float Track::effectiveVolumeDb (double beat) const
    {
        if (! automationEnabled.load() || automation.empty())
            return volumeDb.load();

        if (beat <= automation.front().beat)
            return automation.front().valueDb;

        if (beat >= automation.back().beat)
            return automation.back().valueDb;

        for (size_t i = 0; i + 1 < automation.size(); ++i)
        {
            const auto& a = automation[i];
            const auto& b = automation[i + 1];
            if (beat >= a.beat && beat <= b.beat)
            {
                const double span = b.beat - a.beat;
                if (span <= 1.0e-6)
                    return b.valueDb;

                const float t = (float) ((beat - a.beat) / span);
                return a.valueDb + t * (b.valueDb - a.valueDb);
            }
        }

        return volumeDb.load();
    }

    void Track::setAutomationPoint (double beat, float valueDb)
    {
        beat = juce::jmax (0.0, beat);
        valueDb = juce::jlimit (-60.0f, 6.0f, valueDb);

        for (auto& pt : automation)
        {
            if (std::abs (pt.beat - beat) < 0.06)
            {
                pt.beat = beat;
                pt.valueDb = valueDb;
                std::sort (automation.begin(), automation.end(),
                           [] (const AutomationPoint& x, const AutomationPoint& y) { return x.beat < y.beat; });
                return;
            }
        }

        automation.push_back ({ beat, valueDb });
        std::sort (automation.begin(), automation.end(),
                   [] (const AutomationPoint& x, const AutomationPoint& y) { return x.beat < y.beat; });
    }

    void Track::removeAutomationPoint (int index)
    {
        if (index >= 0 && index < (int) automation.size())
            automation.erase (automation.begin() + index);
    }

    // -----------------------------------------------------------------------------------------
    //  Rendering
    // -----------------------------------------------------------------------------------------

    void Track::render (juce::AudioBuffer<float>& buf, int n, juce::int64 startSample,
                        bool playing, double bpm, const juce::MidiBuffer* liveMidi)
    {
        midi.clear();

        if (notesOffRequested.exchange (false))
        {
            synth.allNotesOff (0, false);
            midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        }

        if (playing)
        {
            const double beatsPerSample = bpm / 60.0 / sampleRate;
            const double b0 = (double) startSample * beatsPerSample;
            const double b1 = (double) (startSample + n) * beatsPerSample;

            for (auto& c : clips)
            {
                if (c->muted)
                    continue;

                if (c->type == Clip::Type::audio && type == Type::audio)
                    mixAudioClip (*c, buf, n, startSample, bpm);
                else if (c->type == Clip::Type::midi && type == Type::instrument)
                    collectMidi (*c, n, b0, b1);
            }

            if (type == Type::instrument && stepPattern.livePlay)
                collectStepPatternMidi (n, b0, b1);
        }

        if (liveMidi != nullptr && type == Type::instrument)
            midi.addEvents (*liveMidi, 0, n, 0);

        // Source stage: VST3i or built-in NuxSynth
        {
            const juce::ScopedTryLock tl (pluginLock);
            if (type == Type::instrument)
            {
                if (tl.isLocked() && instrumentPlugin != nullptr)
                {
                    processPluginInstance (instrumentPlugin.get(), buf, n, midi);
                }
                else
                {
                    synth.renderNextBlock (buf, midi, 0, n);
                    midi.clear();
                }
            }

            // Insert FX VST3 stage
            if (tl.isLocked() && effectPlugin != nullptr)
            {
                fxEmptyMidi.clear();
                processPluginInstance (effectPlugin.get(), buf, n, fxEmptyMidi);
            }
        }

        applyDriveAndCompressor (buf, n);
        applyEq (buf, n);
        applyDelayAndReverb (buf, n, bpm);
    }

    void Track::mixAudioClip (const Clip& clip, juce::AudioBuffer<float>& buf, int n,
                              juce::int64 startSample, double bpm)
    {
        if (clip.audio == nullptr || clip.audio->samples.getNumSamples() < 2)
            return;

        const auto& data      = *clip.audio;
        const double clipStart = clip.startBeat * 60.0 / bpm * sampleRate;
        const double clipLen   = clip.lengthSeconds * sampleRate;

        if ((double) (startSample + n) <= clipStart || (double) startSample >= clipStart + clipLen)
            return;

        const double pitchRatio = clip.getPitchRatio();
        const double ratio      = (data.sampleRate / sampleRate) * pitchRatio;
        const double offsetSamp = clip.offsetSeconds * data.sampleRate;
        const double minAntiClick = juce::jmax (1.0, 0.003 * sampleRate);
        const double fadeInSamp   = juce::jmax (minAntiClick, clip.fadeInBeats * 60.0 / bpm * sampleRate);
        const double fadeOutSamp  = juce::jmax (minAntiClick, clip.fadeOutBeats * 60.0 / bpm * sampleRate);
        const float  clipGain     = juce::Decibels::decibelsToGain (clip.gainDb, -60.0f);

        const int srcChans = data.samples.getNumChannels();
        const int srcLen   = data.samples.getNumSamples();
        const double rawSpan = clip.lengthSeconds * pitchRatio * data.sampleRate;
        const double availSpan = juce::jmax (0.0, (double) srcLen - offsetSamp - 1.001);
        const double sourceSpan = juce::jmin (rawSpan, availSpan);

        for (int i = 0; i < n; ++i)
        {
            const double rel = (double) (startSample + i) - clipStart;
            if (rel < 0.0 || rel >= clipLen)
                continue;

            const double srcPos = clip.reversed
                                    ? (offsetSamp + sourceSpan - 1.0 - rel * ratio)
                                    : (offsetSamp + rel * ratio);

            const int idx = (int) std::floor (srcPos);
            if (idx < 0 || idx + 1 >= srcLen)
                continue;

            const float frac = (float) (srcPos - (double) idx);

            float fadeGain = 1.0f;
            if (rel < fadeInSamp)
            {
                const float t = juce::jlimit (0.0f, 1.0f, (float) (rel / fadeInSamp));
                fadeGain *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            }
            if (clipLen - rel < fadeOutSamp)
            {
                const float t = juce::jlimit (0.0f, 1.0f, (float) ((clipLen - rel) / fadeOutSamp));
                fadeGain *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            }

            const float totalGain = clipGain * fadeGain;

            for (int ch = 0; ch < 2; ++ch)
            {
                const float* src = data.samples.getReadPointer (juce::jmin (ch, srcChans - 1));
                const float s = src[idx] + frac * (src[idx + 1] - src[idx]);
                buf.addSample (ch, i, s * totalGain);
            }
        }
    }

    void Track::collectMidi (const Clip& clip, int n, double beat0, double beat1)
    {
        const double clipEnd = clip.startBeat + clip.midiLengthBeats;
        if (beat1 <= clip.startBeat || (! clip.loopMidi && beat0 >= clipEnd) || clip.midiLengthBeats <= 0.05)
            return;

        const auto toSample = [&] (double beat)
        {
            return juce::jlimit (0, juce::jmax (0, n - 1), (int) ((beat - beat0) / (beat1 - beat0) * n));
        };

        for (const auto& note : clip.notes)
        {
            const int pitched = juce::jlimit (0, 127, note.note + clip.pitchSemitones);
            const double start = clip.startBeat + note.startBeat;
            if (start >= clipEnd)
                continue;

            const double end = juce::jmin (start + note.lengthBeats, clipEnd);
            if (end >= beat0 && end < beat1)
                midi.addEvent (juce::MidiMessage::noteOff (1, pitched), toSample (end));
        }

        for (const auto& note : clip.notes)
        {
            const int pitched = juce::jlimit (0, 127, note.note + clip.pitchSemitones);
            const double start = clip.startBeat + note.startBeat;
            if (start >= clipEnd)
                continue;

            if (start >= beat0 && start < beat1)
                midi.addEvent (juce::MidiMessage::noteOn (1, pitched, note.velocity), toSample (start));
        }
    }

    void Track::collectStepPatternMidi (int n, double beat0, double beat1)
    {
        const int steps = juce::jlimit (1, StepPattern::kMaxSteps, stepPattern.numSteps);
        constexpr double stepLen = 0.25; // 16th note
        const double patBeats = (double) steps * stepLen;

        const int firstCycle = juce::jmax (0, (int) std::floor (beat0 / patBeats));
        const int lastCycle  = juce::jmax (0, (int) std::ceil (beat1 / patBeats));

        const auto toSample = [&] (double beat)
        {
            return juce::jlimit (0, juce::jmax (0, n - 1), (int) ((beat - beat0) / (beat1 - beat0) * n));
        };

        for (int cyc = firstCycle; cyc <= lastCycle; ++cyc)
        {
            const double base = (double) cyc * patBeats;

            for (int s = 0; s < steps; ++s)
            {
                const double swingShift = (s % 2 == 1) ? ((double) stepPattern.swing * 0.125) : 0.0;
                const double stBeat = base + (double) s * stepLen + swingShift;
                const double endBeat = stBeat + 0.20;

                for (int r = 0; r < StepPattern::kNumRows; ++r)
                {
                    const float vel = stepPattern.grid[(size_t) r][(size_t) s];
                    if (vel <= 0.01f)
                        continue;

                    const int noteNum = juce::jlimit (0, 127, stepPattern.pitches[(size_t) r]);
                    if (endBeat >= beat0 && endBeat < beat1)
                        midi.addEvent (juce::MidiMessage::noteOff (1, noteNum), toSample (endBeat));
                    if (stBeat >= beat0 && stBeat < beat1)
                        midi.addEvent (juce::MidiMessage::noteOn (1, noteNum, juce::jlimit (0.05f, 1.0f, vel)),
                                       toSample (stBeat));
                }
            }
        }
    }

    void Track::processPluginInstance (juce::AudioPluginInstance* inst, juce::AudioBuffer<float>& buf,
                                       int n, juce::MidiBuffer& midiMessages)
    {
        if (inst == nullptr)
            return;

        const int ins  = inst->getTotalNumInputChannels();
        const int outs = inst->getTotalNumOutputChannels();
        const int nch  = juce::jmin (pluginBuffer.getNumChannels(), juce::jmax (2, juce::jmax (ins, outs)));

        pluginBuffer.clear (0, n);
        pluginBuffer.copyFrom (0, 0, buf, 0, 0, n);
        pluginBuffer.copyFrom (1, 0, buf, 1, 0, n);

        juce::AudioBuffer<float> view (pluginBuffer.getArrayOfWritePointers(), nch, n);
        inst->processBlock (view, midiMessages);

        buf.copyFrom (0, 0, pluginBuffer, 0, 0, n);
        buf.copyFrom (1, 0, pluginBuffer, outs > 1 ? 1 : 0, 0, n);
        midiMessages.clear();
    }

    void Track::applyDriveAndCompressor (juce::AudioBuffer<float>& buf, int n)
    {
        const float drvDb = driveDb.load();
        const float comp  = compAmount.load();

        if (drvDb < 0.05f && comp < 0.01f)
            return;

        float* l = buf.getWritePointer (0);
        float* r = buf.getWritePointer (1);

        const float preDrive = juce::Decibels::decibelsToGain (drvDb);
        const float postTrim = 1.0f / std::sqrt (juce::jmax (1.0f, preDrive));

        const float atkCoeff = std::exp (-1.0f / (0.008f * (float) sampleRate));
        const float relCoeff = std::exp (-1.0f / (0.120f * (float) sampleRate));
        const float thresh   = juce::Decibels::decibelsToGain (-14.0f - 10.0f * comp);
        const float makeup   = 1.0f + comp * 0.45f;

        for (int i = 0; i < n; ++i)
        {
            float sl = l[i];
            float sr = r[i];

            if (drvDb >= 0.05f)
            {
                sl = std::tanh (sl * preDrive) * postTrim;
                sr = std::tanh (sr * preDrive) * postTrim;
            }

            if (comp >= 0.01f)
            {
                const float det = juce::jmax (std::abs (sl), std::abs (sr));
                compEnv = (det > compEnv) ? (atkCoeff * compEnv + (1.0f - atkCoeff) * det)
                                          : (relCoeff * compEnv + (1.0f - relCoeff) * det);

                float gr = 1.0f;
                if (compEnv > thresh && compEnv > 1.0e-5f)
                {
                    const float over = compEnv / thresh;
                    gr = std::pow (over, -0.65f * comp);
                }

                sl *= gr * makeup;
                sr *= gr * makeup;
            }

            l[i] = sl;
            r[i] = sr;
        }
    }

    void Track::updateEqCoefficients (float lo, float mid, float hi)
    {
        using Coeffs = juce::dsp::IIR::Coefficients<float>;
        const auto sr = sampleRate;

        *lowShelf.state  = *Coeffs::makeLowShelf   (sr, 180.0f,  0.707f, juce::Decibels::decibelsToGain (lo));
        *midPeak.state   = *Coeffs::makePeakFilter (sr, 1100.0f, 0.80f,  juce::Decibels::decibelsToGain (mid));
        *highShelf.state = *Coeffs::makeHighShelf  (sr, 5200.0f, 0.707f, juce::Decibels::decibelsToGain (hi));

        appliedLo  = lo;
        appliedMid = mid;
        appliedHi  = hi;
    }

    void Track::applyEq (juce::AudioBuffer<float>& buf, int n)
    {
        const float lo = eqLow.load(), mid = eqMid.load(), hi = eqHigh.load();

        if (std::abs (lo) < 0.05f && std::abs (mid) < 0.05f && std::abs (hi) < 0.05f)
            return;

        if (std::abs (lo - appliedLo) > 0.01f
            || std::abs (mid - appliedMid) > 0.01f
            || std::abs (hi - appliedHi) > 0.01f)
            updateEqCoefficients (lo, mid, hi);

        juce::dsp::AudioBlock<float> block (buf);
        auto sub = block.getSubBlock (0, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> ctx (sub);
        lowShelf.process (ctx);
        midPeak.process (ctx);
        highShelf.process (ctx);
    }

    void Track::applyDelayAndReverb (juce::AudioBuffer<float>& buf, int n, double bpm)
    {
        const float dMix = delayMix.load();
        const float rMix = reverbMix.load();

        // --- Tempo-synced stereo ping-pong delay (3/16 dotted 8th L, 1/4 R)
        if (dMix >= 0.005f && delayLine.getNumSamples() > 64)
        {
            const int bufLen = delayLine.getNumSamples();
            const double secPerBeat = 60.0 / juce::jlimit (20.0, 300.0, bpm);
            const int delayL = juce::jlimit (32, bufLen - 2, (int) (secPerBeat * 0.75 * sampleRate));
            const int delayR = juce::jlimit (32, bufLen - 2, (int) (secPerBeat * 1.00 * sampleRate));

            float* l = buf.getWritePointer (0);
            float* r = buf.getWritePointer (1);
            float* dl = delayLine.getWritePointer (0);
            float* dr = delayLine.getWritePointer (1);
            constexpr float feedback = 0.40f;

            for (int i = 0; i < n; ++i)
            {
                const int rPosL = (delayWritePos - delayL + bufLen) % bufLen;
                const int rPosR = (delayWritePos - delayR + bufLen) % bufLen;

                const float tapL = dl[rPosL];
                const float tapR = dr[rPosR];

                // Gentle warm low-pass in feedback loop
                delayLpL = delayLpL + 0.35f * ((l[i] * 0.7f + tapR * feedback) - delayLpL);
                delayLpR = delayLpR + 0.35f * ((r[i] * 0.7f + tapL * feedback) - delayLpR);

                dl[delayWritePos] = delayLpL;
                dr[delayWritePos] = delayLpR;

                l[i] += tapL * dMix * 0.65f;
                r[i] += tapR * dMix * 0.65f;

                if (++delayWritePos >= bufLen)
                    delayWritePos = 0;
            }
        }

        // --- Lush stereo algorithmic reverb
        if (rMix >= 0.005f)
        {
            if (std::abs (rMix - appliedRevMix) > 0.01f)
            {
                juce::Reverb::Parameters rp;
                rp.roomSize   = juce::jlimit (0.25f, 0.92f, 0.42f + rMix * 0.45f);
                rp.damping    = 0.38f;
                rp.wetLevel   = rMix * 0.58f;
                rp.dryLevel   = 1.0f - rMix * 0.18f;
                rp.width      = 0.95f;
                rp.freezeMode = 0.0f;
                reverb.setParameters (rp);
                appliedRevMix = rMix;
            }

            reverb.processStereo (buf.getWritePointer (0), buf.getWritePointer (1), n);
        }
    }
}
