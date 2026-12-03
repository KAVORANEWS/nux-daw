#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace nux
{
    inline constexpr const char* kVersionString = "1.0.0";
    inline constexpr int kMaxTracks = 64;
    inline constexpr int kNumPaletteColours = 12;

    /** Colour assigned to the n-th track (or chosen from the track colour picker). */
    inline juce::Colour trackColour (int index)
    {
        static constexpr juce::uint32 palette[kNumPaletteColours] =
        {
            0xff7c5cff, // Neon Violet
            0xff2de2a6, // Studio Mint
            0xffff6b9d, // Coral Pink
            0xffffb454, // Warm Amber
            0xff4cc9f0, // Sky Cyan
            0xffb8e986, // Lime Pulse
            0xfff25f5c, // Punch Red
            0xff9d8cff, // Soft Indigo
            0xff00bbf9, // Electric Blue
            0xfff15bb5, // Magenta
            0xfffee440, // Solar Yellow
            0xff00f5d4  // Aqua Glow
        };

        const int wrapped = ((index % kNumPaletteColours) + kNumPaletteColours) % kNumPaletteColours;
        return juce::Colour (palette[(size_t) wrapped]);
    }

    /** Musical scale membership check for Piano Roll highlighting and melodic tools.
        scaleId: 0=Off, 1=Major, 2=Natural Minor, 3=Minor Pentatonic,
                 4=Major Pentatonic, 5=Dorian, 6=Harmonic Minor, 7=Blues
    */
    inline bool isNoteInScale (int midiNote, int rootPitchClass, int scaleId)
    {
        if (scaleId <= 0)
            return true;

        const int degree = (((midiNote - rootPitchClass) % 12) + 12) % 12;

        switch (scaleId)
        {
            case 1: // Major
            {
                static constexpr bool mask[12] = { true, false, true, false, true, true, false, true, false, true, false, true };
                return mask[degree];
            }
            case 2: // Natural Minor
            {
                static constexpr bool mask[12] = { true, false, true, true, false, true, false, true, true, false, true, false };
                return mask[degree];
            }
            case 3: // Minor Pentatonic
            {
                static constexpr bool mask[12] = { true, false, false, true, false, true, false, true, false, false, true, false };
                return mask[degree];
            }
            case 4: // Major Pentatonic
            {
                static constexpr bool mask[12] = { true, false, true, false, true, false, false, true, false, true, false, false };
                return mask[degree];
            }
            case 5: // Dorian
            {
                static constexpr bool mask[12] = { true, false, true, true, false, true, false, true, false, true, true, false };
                return mask[degree];
            }
            case 6: // Harmonic Minor
            {
                static constexpr bool mask[12] = { true, false, true, true, false, true, false, true, true, false, false, true };
                return mask[degree];
            }
            case 7: // Blues
            {
                static constexpr bool mask[12] = { true, false, false, true, false, true, true, true, false, false, true, false };
                return mask[degree];
            }
            default:
                break;
        }

        return true;
    }

    inline const char* pitchClassName (int root)
    {
        static constexpr const char* names[12] =
        {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        return names[((root % 12) + 12) % 12];
    }
}
