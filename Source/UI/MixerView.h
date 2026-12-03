#pragma once

#include "../Engine/AudioEngine.h"
#include "NuxLookAndFeel.h"

namespace nux
{
    /** Studio channel strips for every track plus the master limiter bus. */
    class MixerView : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit MixerView (AudioEngine& e);
        ~MixerView() override;

        void paint (juce::Graphics& g) override;
        void resized() override;

        std::function<void()>       onOpenPluginManager;
        std::function<void(Track*)> onSelectTrack;

        static constexpr int stripWidth = 138;

    private:
        class Strip;
        class MasterStrip;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void syncStrips();
        void rebuild();

        AudioEngine& engine;
        juce::Viewport viewport;
        juce::Component stripHolder;
        juce::OwnedArray<Strip> strips;
        std::unique_ptr<MasterStrip> master;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
    };
}
