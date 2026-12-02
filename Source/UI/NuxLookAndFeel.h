#pragma once

#include "../Common.h"

namespace nux
{
    namespace colours
    {
        inline const juce::Colour background  { 0xff14161b };
        inline const juce::Colour panel       { 0xff1c1f26 };
        inline const juce::Colour panelLight  { 0xff262a33 };
        inline const juce::Colour outline     { 0xff2f3541 };
        inline const juce::Colour text        { 0xffe7eaf0 };
        inline const juce::Colour textDim     { 0xff8a93a3 };
        inline const juce::Colour accent      { 0xff7c5cff };
        inline const juce::Colour accent2     { 0xff2de2a6 };
        inline const juce::Colour record      { 0xffff4d6d };
        inline const juce::Colour warn        { 0xffffc857 };
    }

    inline juce::Font uiFont (float height, bool bold = false)
    {
        juce::Font f (juce::FontOptions { height });
        return bold ? f.boldened() : f;
    }

    class NuxLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        NuxLookAndFeel()
        {
            using namespace colours;

            setColour (juce::ResizableWindow::backgroundColourId, background);
            setColour (juce::Label::textColourId, text);
            setColour (juce::Label::outlineWhenEditingColourId, accent);

            setColour (juce::TextButton::buttonColourId, panelLight);
            setColour (juce::TextButton::buttonOnColourId, accent);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, juce::Colours::white);

            setColour (juce::Slider::thumbColourId, accent);
            setColour (juce::Slider::trackColourId, accent);
            setColour (juce::Slider::backgroundColourId, outline);
            setColour (juce::Slider::rotarySliderFillColourId, accent);
            setColour (juce::Slider::rotarySliderOutlineColourId, outline);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxBackgroundColourId, panel);
            setColour (juce::Slider::textBoxOutlineColourId, outline);

            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::headerTextColourId, textDim);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

            setColour (juce::ComboBox::backgroundColourId, panelLight);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::arrowColourId, textDim);

            setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff4a5263));
            setColour (juce::TextEditor::backgroundColourId, panel);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::outlineColourId, outline);
            setColour (juce::TextEditor::focusedOutlineColourId, accent);

            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, outline);

            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::ListBox::textColourId, text);
            setColour (juce::ListBox::outlineColourId, outline);

            setColour (juce::TabbedComponent::backgroundColourId, background);
            setColour (juce::TabbedComponent::outlineColourId, outline);
            setColour (juce::TabbedButtonBar::tabOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::TabbedButtonBar::frontOutlineColourId, accent);
            setColour (juce::TabbedButtonBar::tabTextColourId, textDim);
            setColour (juce::TabbedButtonBar::frontTextColourId, text);

            setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.8f));
            setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.3f));
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return uiFont (juce::jmin (13.0f, (float) buttonHeight * 0.6f), true);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                                   bool highlighted, bool down) override
        {
            auto area = b.getLocalBounds().toFloat().reduced (0.5f);
            auto c = bg;

            if (highlighted) c = c.brighter (0.12f);
            if (down)        c = c.darker (0.15f);

            g.setColour (c);
            g.fillRoundedRectangle (area, 5.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (area, 5.0f, 1.0f);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
            const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
            const auto centre = bounds.getCentre();
            const float angle = startAngle + pos * (endAngle - startAngle);
            const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            const float arcR = radius - 2.0f;

            juce::Path track;
            track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (colours::outline);
            g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
            g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const float inner = radius * 0.35f, outer = radius * 0.8f;
            g.setColour (colours::text);
            g.drawLine (centre.x + inner * std::sin (angle), centre.y - inner * std::cos (angle),
                        centre.x + outer * std::sin (angle), centre.y - outer * std::cos (angle), 2.0f);
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                               float minPos, float maxPos, juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style == juce::Slider::LinearVertical)
            {
                const float cx = (float) x + (float) w * 0.5f;
                g.setColour (colours::outline);
                g.fillRoundedRectangle (cx - 2.0f, (float) y, 4.0f, (float) h, 2.0f);

                g.setColour (s.findColour (juce::Slider::trackColourId));
                g.fillRoundedRectangle (cx - 2.0f, sliderPos, 4.0f, (float) (y + h) - sliderPos, 2.0f);

                auto thumb = juce::Rectangle<float> (juce::jmin (30.0f, (float) w - 4.0f), 14.0f).withCentre ({ cx, sliderPos });
                g.setColour (juce::Colour (0xffd5d9e2));
                g.fillRoundedRectangle (thumb, 3.0f);
                g.setColour (colours::background);
                g.drawLine (thumb.getX() + 4.0f, thumb.getCentreY(), thumb.getRight() - 4.0f, thumb.getCentreY(), 1.5f);
            }
            else
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
            }
        }
    };
}
