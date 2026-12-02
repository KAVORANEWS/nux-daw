#pragma once

#include "NuxLookAndFeel.h"

namespace nux
{
    /** Stereo peak meter fed by two atomics that the audio thread raises and this component resets. */
    class Meter : public juce::Component, private juce::Timer
    {
    public:
        Meter (std::atomic<float>& left, std::atomic<float>& right, bool horizontalLayout = false)
            : l (left), r (right), horizontal (horizontalLayout)
        {
            setInterceptsMouseClicks (false, false);
            startTimerHz (30);
        }

        ~Meter() override { stopTimer(); }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();
            g.setColour (colours::background);
            g.fillRoundedRectangle (area, 2.0f);

            auto bars = area.reduced (1.0f);

            if (horizontal)
            {
                drawBar (g, bars.removeFromTop (bars.getHeight() * 0.5f - 0.5f), dispL);
                bars.removeFromTop (1.0f);
                drawBar (g, bars, dispR);
            }
            else
            {
                drawBar (g, bars.removeFromLeft (bars.getWidth() * 0.5f - 0.5f), dispL);
                bars.removeFromLeft (1.0f);
                drawBar (g, bars, dispR);
            }
        }

    private:
        static float toProportion (float gain)
        {
            const float db = juce::Decibels::gainToDecibels (gain, -60.0f);
            return juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 6.0f, 0.0f, 1.0f));
        }

        void drawBar (juce::Graphics& g, juce::Rectangle<float> r0, float level) const
        {
            const float p = toProportion (level);
            juce::ColourGradient grad;

            if (horizontal)
            {
                grad = juce::ColourGradient (colours::accent2, r0.getX(), 0.0f, colours::record, r0.getRight(), 0.0f, false);
                grad.addColour (0.75, colours::warn);
                g.setGradientFill (grad);
                g.fillRect (r0.withWidth (r0.getWidth() * p));
            }
            else
            {
                grad = juce::ColourGradient (colours::record, 0.0f, r0.getY(), colours::accent2, 0.0f, r0.getBottom(), false);
                grad.addColour (0.25, colours::warn);
                g.setGradientFill (grad);
                const float hgt = r0.getHeight() * p;
                g.fillRect (r0.withTop (r0.getBottom() - hgt));
            }
        }

        void timerCallback() override
        {
            const float nl = l.exchange (0.0f);
            const float nr = r.exchange (0.0f);
            const float newL = juce::jmax (nl, dispL * 0.86f);
            const float newR = juce::jmax (nr, dispR * 0.86f);

            if (std::abs (newL - dispL) > 1.0e-4f || std::abs (newR - dispR) > 1.0e-4f)
            {
                dispL = newL;
                dispR = newR;
                repaint();
            }
        }

        std::atomic<float>& l;
        std::atomic<float>& r;
        bool horizontal;
        float dispL = 0.0f, dispR = 0.0f;
    };
}
