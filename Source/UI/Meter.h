#pragma once

#include "NuxLookAndFeel.h"

namespace nux
{
    /** Stereo peak + peak-hold LED meter fed by two atomics raised by the audio thread. */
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
                drawBar (g, bars.removeFromTop (bars.getHeight() * 0.5f - 0.5f), dispL, holdL);
                bars.removeFromTop (1.0f);
                drawBar (g, bars, dispR, holdR);
            }
            else
            {
                drawBar (g, bars.removeFromLeft (bars.getWidth() * 0.5f - 0.5f), dispL, holdL);
                bars.removeFromLeft (1.0f);
                drawBar (g, bars, dispR, holdR);
            }
        }

    private:
        static float toProportion (float gain)
        {
            const float db = juce::Decibels::gainToDecibels (gain, -60.0f);
            return juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 6.0f, 0.0f, 1.0f));
        }

        void drawBar (juce::Graphics& g, juce::Rectangle<float> r0, float level, float hold) const
        {
            const float p  = toProportion (level);
            const float hp = toProportion (hold);
            juce::ColourGradient grad;

            if (horizontal)
            {
                grad = juce::ColourGradient (colours::accent2, r0.getX(), 0.0f, colours::record, r0.getRight(), 0.0f, false);
                grad.addColour (0.76, colours::warn);
                g.setGradientFill (grad);
                g.fillRect (r0.withWidth (r0.getWidth() * p));

                if (hp > 0.02f)
                {
                    g.setColour (hold >= 0.99f ? colours::record : juce::Colours::white.withAlpha (0.8f));
                    g.fillRect (r0.getX() + r0.getWidth() * hp - 1.0f, r0.getY(), 1.5f, r0.getHeight());
                }
            }
            else
            {
                grad = juce::ColourGradient (colours::record, 0.0f, r0.getY(), colours::accent2, 0.0f, r0.getBottom(), false);
                grad.addColour (0.24, colours::warn);
                g.setGradientFill (grad);
                const float hgt = r0.getHeight() * p;
                g.fillRect (r0.withTop (r0.getBottom() - hgt));

                if (hp > 0.02f)
                {
                    g.setColour (hold >= 0.99f ? colours::record : juce::Colours::white.withAlpha (0.8f));
                    const float hy = r0.getBottom() - r0.getHeight() * hp;
                    g.fillRect (r0.getX(), hy, r0.getWidth(), 1.5f);
                }
            }
        }

        void timerCallback() override
        {
            const float nl = l.exchange (0.0f);
            const float nr = r.exchange (0.0f);
            const float newL = juce::jmax (nl, dispL * 0.85f);
            const float newR = juce::jmax (nr, dispR * 0.85f);

            if (newL >= holdL) { holdL = newL; holdFramesL = 24; }
            else if (holdFramesL > 0) { --holdFramesL; }
            else { holdL *= 0.93f; }

            if (newR >= holdR) { holdR = newR; holdFramesR = 24; }
            else if (holdFramesR > 0) { --holdFramesR; }
            else { holdR *= 0.93f; }

            if (std::abs (newL - dispL) > 1.0e-4f || std::abs (newR - dispR) > 1.0e-4f
                || holdL > 1.0e-3f || holdR > 1.0e-3f)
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
        float holdL = 0.0f, holdR = 0.0f;
        int holdFramesL = 0, holdFramesR = 0;
    };
}
