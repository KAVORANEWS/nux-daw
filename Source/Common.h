#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace nux
{
    /** Colour assigned to the n-th track. */
    inline juce::Colour trackColour (int index)
    {
        static const juce::uint32 palette[] = { 0xff7c5cff, 0xff2de2a6, 0xffff6b9d, 0xffffb454,
                                                0xff4cc9f0, 0xffb8e986, 0xfff25f5c, 0xff9d8cff };
        return juce::Colour (palette[(size_t) index % (sizeof (palette) / sizeof (palette[0]))]);
    }

    constexpr int kMaxTracks = 64;
}
