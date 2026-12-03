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
        bool   selected    = false;
    };

    /** Timeline section marker (e.g. INTRO, VERSE, DROP, OUTRO). */
    struct Marker
    {
        double       beat = 0.0;
        juce::String name { "Marker" };
        juce::Colour colour { 0xff7c5cff };
    };

    /** Automation breakpoint for per-track volume automation (in dB, -60 .. +6). */
    struct AutomationPoint
    {
        double beat    = 0.0;
        float  valueDb = 0.0f;
    };

    /** Built-in 8-row x 32-step pattern stored per track for beatmaking & melodic sequencing. */
    struct StepPattern
    {
        static constexpr int kNumRows  = 8;
        static constexpr int kMaxSteps = 32;

        int   numSteps = 16;     // 16 or 32 (16th-note steps)
        float swing    = 0.0f;   // 0.0 .. 0.60
        bool  livePlay = false;  // when true, plays directly in sync with the transport

        std::array<int, kNumRows> pitches = { 36, 38, 39, 42, 46, 41, 37, 49 };
        std::array<std::array<float, kMaxSteps>, kNumRows> grid {};

        void clear()
        {
            for (auto& row : grid)
                row.fill (0.0f);
        }

        void setDefaultDrumPitches()
        {
            pitches = { 36, 38, 39, 42, 46, 41, 37, 49 };
        }

        void setDefaultSynthPitches()
        {
            pitches = { 72, 70, 67, 65, 63, 60, 55, 48 };
        }

        static const char* drumRowName (int row)
        {
            static constexpr const char* labels[kNumRows] =
            {
                "KICK 808", "SNARE", "CLAP", "CH HAT", "OP HAT", "LOW TOM", "RIM PERC", "CRASH"
            };
            return labels[(size_t) juce::jlimit (0, kNumRows - 1, row)];
        }

        void loadPreset (int presetId, bool drumMode)
        {
            clear();
            if (drumMode)
                setDefaultDrumPitches();
            else
                setDefaultSynthPitches();

            numSteps = 16;

            if (presetId == 1) // Four-on-the-Floor House / EDM
            {
                swing = 0.08f;
                for (int s = 0; s < 16; s += 4) grid[0][(size_t) s] = 0.95f; // Kick
                grid[1][4] = 0.90f; grid[1][12] = 0.92f;                     // Snare
                grid[2][4] = 0.78f; grid[2][12] = 0.82f;                     // Clap
                for (int s = 0; s < 16; s += 2) grid[3][(size_t) s] = 0.62f; // Closed Hat
                for (int s = 2; s < 16; s += 4) grid[4][(size_t) s] = 0.82f; // Open Hat offbeat
                grid[7][0] = 0.75f;                                          // Crash on 1
            }
            else if (presetId == 2) // Trap / 808 Bounce
            {
                swing = 0.04f;
                grid[0][0] = 1.0f; grid[0][3] = 0.82f; grid[0][6] = 0.88f; grid[0][10] = 0.94f; grid[0][14] = 0.74f;
                grid[1][4] = 0.92f; grid[1][12] = 0.95f;
                grid[2][12] = 0.85f;
                for (int s = 0; s < 16; ++s)
                    grid[3][(size_t) s] = (s % 2 == 0) ? 0.82f : 0.52f;
                grid[4][7] = 0.78f; grid[4][15] = 0.78f;
                grid[6][9] = 0.68f;
            }
            else if (presetId == 3) // Boom-Bap / Lo-Fi Groove
            {
                swing = 0.22f;
                grid[0][0] = 0.95f; grid[0][7] = 0.72f; grid[0][8] = 0.88f; grid[0][10] = 0.80f;
                grid[1][4] = 0.90f; grid[1][12] = 0.92f; grid[1][15] = 0.42f;
                for (int s = 0; s < 16; s += 2)
                    grid[3][(size_t) s] = (s % 4 == 0) ? 0.78f : 0.55f;
                grid[4][14] = 0.74f;
                grid[5][11] = 0.65f;
            }
            else if (presetId == 4) // Synthwave Driving Arp
            {
                swing = 0.0f;
                if (! drumMode)
                {
                    const int rowOrder[16] = { 7, 5, 4, 2, 0, 2, 4, 5, 7, 5, 3, 2, 1, 2, 4, 5 };
                    for (int s = 0; s < 16; ++s)
                        grid[(size_t) rowOrder[s]][(size_t) s] = (s % 4 == 0) ? 0.92f : 0.72f;
                }
                else
                {
                    for (int s = 0; s < 16; s += 4) grid[0][(size_t) s] = 0.96f;
                    grid[1][4] = 0.94f; grid[1][12] = 0.94f;
                    for (int s = 0; s < 16; ++s) grid[3][(size_t) s] = (s % 4 == 2) ? 0.85f : 0.55f;
                    grid[5][13] = 0.78f; grid[5][14] = 0.82f; grid[5][15] = 0.88f;
                }
            }
        }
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

        Type         type = Type::audio;
        juce::String name;
        juce::Colour colour { juce::Colours::orange };
        double       startBeat = 0.0;
        bool         muted     = false;

        // non-destructive clip parameters
        float  gainDb         = 0.0f;   // -24 .. +12 dB
        double fadeInBeats    = 0.0;    // curved fade-in
        double fadeOutBeats   = 0.0;    // curved fade-out
        int    pitchSemitones = 0;      // -24 .. +24 semitones
        bool   reversed       = false;  // reverse playback for audio clips

        // audio
        juce::File                 file;
        std::shared_ptr<AudioData> audio;
        double offsetSeconds = 0.0;     // trim at the start of the source
        double lengthSeconds = 0.0;

        // midi
        double                midiLengthBeats = 4.0;
        bool                  loopMidi        = false;
        std::vector<MidiNote> notes;

        double getPitchRatio() const
        {
            return pitchSemitones == 0 ? 1.0 : std::pow (2.0, (double) pitchSemitones / 12.0);
        }

        double getLengthBeats (double bpm) const
        {
            return type == Type::audio ? lengthSeconds * bpm / 60.0 : midiLengthBeats;
        }

        double getEndBeat (double bpm) const { return startBeat + getLengthBeats (bpm); }

        void setLengthBeats (double beats, double bpm)
        {
            if (type == Type::audio)
            {
                const double rate = getPitchRatio();
                const double maxSeconds = audio != nullptr
                                            ? juce::jmax (0.01, (audio->getDurationSeconds() - offsetSeconds) / rate)
                                            : beats * 60.0 / bpm;
                lengthSeconds = juce::jlimit (0.01, maxSeconds, beats * 60.0 / bpm);
            }
            else
            {
                midiLengthBeats = juce::jmax (0.25, beats);
            }

            const double totalBeats = getLengthBeats (bpm);
            fadeInBeats  = juce::jlimit (0.0, totalBeats * 0.9, fadeInBeats);
            fadeOutBeats = juce::jlimit (0.0, totalBeats * 0.9, fadeOutBeats);
        }
    };
}
