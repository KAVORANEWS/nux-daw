#pragma once

#include "../Common.h"

namespace nux
{
    /** A Viewport that reports its scroll position so rulers / headers can follow it. */
    class SyncViewport : public juce::Viewport
    {
    public:
        std::function<void (juce::Rectangle<int>)> onVisibleAreaChanged;

        void visibleAreaChanged (const juce::Rectangle<int>& area) override
        {
            if (onVisibleAreaChanged)
                onVisibleAreaChanged (area);
        }
    };
}
