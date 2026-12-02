#pragma once

#include "../Common.h"

namespace nux
{
    struct MidiNote
    {
        int    note        = 60;
        double startBeat   = 0.0;   // relative to the start of the clip
        double lengthBeats = 1.0;
        float  velocity    = 0.8f;
    };

    /** Decoded audio kept in memory plus a coarse min/max overview for drawing. */
    struct AudioData
    {
        static constexpr int samplesPerPeak = 256;

        juce::AudioBuffer<float> samples;
        double sampleRate = 44100.0;
        std::vector<float> peakMin, peakMax;

        double getDurationSeconds() const
        {
            return sampleRate > 0.0 ? (double) samples.getNumSamples() / sampleRate : 0.0;
        }

        void buildPeaks()
        {
            const int n        = samples.getNumSamples();
            const int numPeaks = (n + samplesPerPeak - 1) / samplesPerPeak;
            peakMin.assign ((size_t) numPeaks, 0.0f);
            peakMax.assign ((size_t) numPeaks, 0.0f);

            for (int p = 0; p < numPeaks; ++p)
            {
                const int start = p * samplesPerPeak;
                const int len   = juce::jmin (samplesPerPeak, n - start);
                float lo = 0.0f, hi = 0.0f;

                for (int ch = 0; ch < samples.getNumChannels(); ++ch)
                {
                    auto range = samples.findMinMax (ch, start, len);
                    lo = juce::jmin (lo, range.getStart());
                    hi = juce::jmax (hi, range.getEnd());
                }

                peakMin[(size_t) p] = lo;
                peakMax[(size_t) p] = hi;
            }
        }
    };

    /** A region on the timeline. Either audio or MIDI. Positions are in beats. */
    struct Clip
    {
        enum class Type { audio, midi };

        Type type = Type::audio;
        juce::String name;
        juce::Colour colour { juce::Colours::orange };
        double startBeat = 0.0;

        // audio
        juce::File file;
        std::shared_ptr<AudioData> audio;
        double offsetSeconds = 0.0;   // trim at the start of the source
        double lengthSeconds = 0.0;

        // midi
        double midiLengthBeats = 4.0;
        std::vector<MidiNote> notes;

        double getLengthBeats (double bpm) const
        {
            return type == Type::audio ? lengthSeconds * bpm / 60.0 : midiLengthBeats;
        }

        double getEndBeat (double bpm) const { return startBeat + getLengthBeats (bpm); }

        void setLengthBeats (double beats, double bpm)
        {
            if (type == Type::audio)
            {
                const double maxSeconds = audio != nullptr ? audio->getDurationSeconds() - offsetSeconds : beats * 60.0 / bpm;
                lengthSeconds = juce::jlimit (0.01, juce::jmax (0.01, maxSeconds), beats * 60.0 / bpm);
            }
            else
            {
                midiLengthBeats = juce::jmax (0.25, beats);
            }
        }
    };
}
