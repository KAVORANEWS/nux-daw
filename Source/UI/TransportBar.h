#pragma once

#include "../Engine/AudioEngine.h"
#include "Meter.h"

namespace nux
{
    /** Button that draws a transport icon (or a text label) instead of using a font glyph. */
    class TransportButton : public juce::Button
    {
    public:
        enum class Icon { rewind, play, stop, record, text };

        TransportButton (const juce::String& name, Icon i, const juce::String& label = {})
            : juce::Button (name), icon (i), text (label)
        {
            setWantsKeyboardFocus (false);
            setClickingTogglesState (false);
        }

        juce::Colour activeColour { colours::accent };

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            auto area = getLocalBounds().toFloat().reduced (1.0f);
            const bool on = getToggleState();

            auto bg = on ? activeColour : colours::panelLight;
            if (highlighted) bg = bg.brighter (0.12f);
            if (down)        bg = bg.darker (0.15f);

            g.setColour (bg);
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (area, 6.0f, 1.0f);

            auto ic = area.withSizeKeepingCentre (14.0f, 14.0f);
            g.setColour (on ? juce::Colours::white : colours::text);

            switch (icon)
            {
                case Icon::play:
                {
                    juce::Path p;
                    p.addTriangle (ic.getX() + 1, ic.getY(), ic.getX() + 1, ic.getBottom(), ic.getRight(), ic.getCentreY());
                    g.fillPath (p);
                    break;
                }
                case Icon::stop:
                    g.fillRect (ic.reduced (1.0f));
                    break;
                case Icon::record:
                    g.setColour (on ? juce::Colours::white : colours::record);
                    g.fillEllipse (ic);
                    break;
                case Icon::rewind:
                {
                    juce::Path p;
                    p.addTriangle (ic.getRight(), ic.getY(), ic.getRight(), ic.getBottom(), ic.getX() + 3, ic.getCentreY());
                    g.fillPath (p);
                    g.fillRect (ic.getX(), ic.getY(), 2.0f, ic.getHeight());
                    break;
                }
                case Icon::text:
                    g.setFont (uiFont (12.0f, true));
                    g.drawText (text, getLocalBounds(), juce::Justification::centred);
                    break;
            }
        }

    private:
        Icon icon;
        juce::String text;
    };

    class TransportBar : public juce::Component, private juce::Timer
    {
    public:
        explicit TransportBar (AudioEngine& e);
        ~TransportBar() override;

        void paint (juce::Graphics& g) override;
        void resized() override;

        std::function<void (const juce::String&)> onError;   // lets MainComponent show error dialogs

        void togglePlay();
        void toggleRecord();
        void stopOrRewind();

    private:
        void timerCallback() override;

        AudioEngine& engine;

        TransportButton rewindButton { "rewind", TransportButton::Icon::rewind };
        TransportButton playButton   { "play",   TransportButton::Icon::play };
        TransportButton stopButton   { "stop",   TransportButton::Icon::stop };
        TransportButton recordButton { "record", TransportButton::Icon::record };
        TransportButton loopButton   { "loop",   TransportButton::Icon::text, "LOOP" };
        TransportButton clickButton  { "click",  TransportButton::Icon::text, "CLICK" };

        juce::Label barsLabel, timeLabel, tempoCaption, sigLabel, masterCaption;
        juce::Slider tempoSlider, masterSlider;
        Meter masterMeter;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
    };
}
