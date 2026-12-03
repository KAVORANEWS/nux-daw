#pragma once

#include "../Engine/AudioEngine.h"
#include "Meter.h"

namespace nux
{
    /** Button that draws crisp vector transport icons or compact studio text badges. */
    class TransportButton : public juce::Button
    {
    public:
        enum class Icon { rewind, play, stop, record, undo, redo, text };

        TransportButton (const juce::String& name, Icon i, const juce::String& label = {})
            : juce::Button (name), icon (i), text (label)
        {
            setWantsKeyboardFocus (false);
            setClickingTogglesState (false);
        }

        juce::Colour activeColour { colours::accent };

        void setLabelText (const juce::String& newLabel)
        {
            if (text != newLabel)
            {
                text = newLabel;
                repaint();
            }
        }

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            auto area = getLocalBounds().toFloat().reduced (1.0f);
            const bool on = getToggleState();
            const bool enabled = isEnabled();

            auto bg = on ? activeColour : colours::panelLight;
            if (enabled)
            {
                if (highlighted) bg = bg.brighter (0.14f);
                if (down)        bg = bg.darker (0.15f);
            }
            else
            {
                bg = colours::panel.brighter (0.04f);
            }

            g.setColour (bg);
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (on ? activeColour.brighter (0.25f) : colours::outline);
            g.drawRoundedRectangle (area, 6.0f, 1.0f);

            auto ic = area.withSizeKeepingCentre (13.0f, 13.0f);
            g.setColour (! enabled ? colours::textDim.withAlpha (0.4f) : (on ? juce::Colours::white : colours::text));

            switch (icon)
            {
                case Icon::play:
                {
                    juce::Path p;
                    p.addTriangle (ic.getX() + 1.0f, ic.getY(), ic.getX() + 1.0f, ic.getBottom(),
                                   ic.getRight(), ic.getCentreY());
                    g.fillPath (p);
                    break;
                }
                case Icon::stop:
                    g.fillRoundedRectangle (ic.reduced (1.0f), 1.5f);
                    break;
                case Icon::record:
                    g.setColour (on ? juce::Colours::white : colours::record);
                    g.fillEllipse (ic.reduced (0.5f));
                    break;
                case Icon::rewind:
                {
                    juce::Path p;
                    p.addTriangle (ic.getRight(), ic.getY() + 0.5f, ic.getRight(), ic.getBottom() - 0.5f,
                                   ic.getX() + 3.0f, ic.getCentreY());
                    g.fillPath (p);
                    g.fillRect (ic.getX(), ic.getY() + 0.5f, 2.0f, ic.getHeight() - 1.0f);
                    break;
                }
                case Icon::undo:
                {
                    juce::Path p;
                    p.addCentredArc (ic.getCentreX() + 1.0f, ic.getCentreY() + 1.5f, 4.8f, 4.8f, 0.0f,
                                     -0.8f, 2.5f, true);
                    g.strokePath (p, juce::PathStrokeType (1.8f));
                    juce::Path arr;
                    arr.addTriangle (ic.getX() + 1.0f, ic.getY() + 4.5f,
                                     ic.getX() + 6.5f, ic.getY() + 1.5f,
                                     ic.getX() + 6.0f, ic.getY() + 7.0f);
                    g.fillPath (arr);
                    break;
                }
                case Icon::redo:
                {
                    juce::Path p;
                    p.addCentredArc (ic.getCentreX() - 1.0f, ic.getCentreY() + 1.5f, 4.8f, 4.8f, 0.0f,
                                     -2.5f, 0.8f, true);
                    g.strokePath (p, juce::PathStrokeType (1.8f));
                    juce::Path arr;
                    arr.addTriangle (ic.getRight() - 1.0f, ic.getY() + 4.5f,
                                     ic.getRight() - 6.5f, ic.getY() + 1.5f,
                                     ic.getRight() - 6.0f, ic.getY() + 7.0f);
                    g.fillPath (arr);
                    break;
                }
                case Icon::text:
                    g.setFont (uiFont (11.0f, true));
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

        std::function<void (const juce::String&)> onError;
        std::function<void()>                     onProjectMutated;

        void togglePlay();
        void toggleRecord();
        void stopOrRewind();
        void tapTempo();

    private:
        void timerCallback() override;
        void showTimeSigMenu();

        AudioEngine& engine;

        TransportButton undoButton    { "undo",    TransportButton::Icon::undo };
        TransportButton redoButton    { "redo",    TransportButton::Icon::redo };
        TransportButton rewindButton  { "rewind",  TransportButton::Icon::rewind };
        TransportButton playButton    { "play",    TransportButton::Icon::play };
        TransportButton stopButton    { "stop",    TransportButton::Icon::stop };
        TransportButton recordButton  { "record",  TransportButton::Icon::record };
        TransportButton loopButton    { "loop",    TransportButton::Icon::text, "LOOP" };
        TransportButton clickButton   { "click",   TransportButton::Icon::text, "CLICK" };
        TransportButton countInButton { "countin", TransportButton::Icon::text, "1-BAR" };
        TransportButton panicButton   { "panic",   TransportButton::Icon::text, "PANIC" };
        TransportButton tapButton     { "tap",     TransportButton::Icon::text, "TAP" };
        TransportButton sigButton     { "sig",     TransportButton::Icon::text, "4/4" };
        TransportButton limiterButton { "limiter", TransportButton::Icon::text, "LIM" };

        juce::Label  barsLabel, timeLabel, tempoCaption, cpuLabel;
        juce::Slider tempoSlider, masterSlider;
        Meter        masterMeter;

        juce::Rectangle<int> lcdBounds;
        std::vector<double> tapTimes;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
    };
}
