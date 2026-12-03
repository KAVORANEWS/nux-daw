#pragma once

#include "../Common.h"

namespace nux
{
    namespace colours
    {
        inline const juce::Colour background  { 0xff101218 };
        inline const juce::Colour panel       { 0xff181b24 };
        inline const juce::Colour panelLight  { 0xff222734 };
        inline const juce::Colour card        { 0xff1d212c };
        inline const juce::Colour outline     { 0xff2d3446 };
        inline const juce::Colour text        { 0xffeceff5 };
        inline const juce::Colour textDim     { 0xff8b95a8 };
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
            setColour (juce::Slider::textBoxBackgroundColourId, background);
            setColour (juce::Slider::textBoxOutlineColourId, outline);

            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::headerTextColourId, accent2);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

            setColour (juce::ComboBox::backgroundColourId, panelLight);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::arrowColourId, textDim);

            setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff485166));
            setColour (juce::TextEditor::backgroundColourId, background);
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

            setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.85f));
            setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.35f));
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return uiFont (juce::jmin (12.0f, (float) buttonHeight * 0.56f), true);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                             bool, bool) override
        {
            g.setFont (getTextButtonFont (button, button.getHeight()));
            g.setColour (button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                    : juce::TextButton::textColourOffId)
                               .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
            g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (3, 1),
                              juce::Justification::centred, 1, 0.85f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                                   bool highlighted, bool down) override
        {
            auto area = b.getLocalBounds().toFloat().reduced (0.5f);
            auto c = bg;

            if (highlighted) c = c.brighter (0.14f);
            if (down)        c = c.darker (0.16f);

            g.setColour (c);
            g.fillRoundedRectangle (area, 5.0f);
            g.setColour (b.getToggleState() ? c.brighter (0.28f) : colours::outline);
            g.drawRoundedRectangle (area, 5.0f, 1.0f);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.5f);
            const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
            if (radius < 4.0f)
                return;

            const auto centre = bounds.getCentre();
            const float angle = startAngle + pos * (endAngle - startAngle);
            const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            const float arcR = radius - 2.0f;

            // Inner dark hardware cap
            const float capR = juce::jmax (2.0f, arcR - 3.5f);
            g.setColour (colours::background.brighter (0.06f));
            g.fillEllipse (centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f);

            juce::Path track;
            track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (colours::outline);
            g.strokePath (track, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const auto fillCol = s.findColour (juce::Slider::rotarySliderFillColourId);
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f,
                                 juce::jmin (from, angle), juce::jmax (from, angle), true);
            g.setColour (fillCol);
            g.strokePath (value, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const float inner = radius * 0.25f, outer = radius * 0.72f;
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
                g.setColour (colours::background);
                g.fillRoundedRectangle (cx - 2.5f, (float) y, 5.0f, (float) h, 2.5f);

                g.setColour (s.findColour (juce::Slider::trackColourId));
                g.fillRoundedRectangle (cx - 2.0f, sliderPos, 4.0f, (float) (y + h) - sliderPos, 2.0f);

                auto thumb = juce::Rectangle<float> (juce::jmin (28.0f, (float) w - 4.0f), 13.0f)
                                 .withCentre ({ cx, sliderPos });
                g.setColour (juce::Colour (0xffdde2ec));
                g.fillRoundedRectangle (thumb, 3.0f);
                g.setColour (colours::background);
                g.drawLine (thumb.getX() + 4.0f, thumb.getCentreY(), thumb.getRight() - 4.0f, thumb.getCentreY(), 1.5f);
            }
            else
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
            }
        }

        juce::Font getComboBoxFont (juce::ComboBox& box) override
        {
            return uiFont (juce::jmin (12.5f, (float) box.getHeight() * 0.56f), false);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (4, 1, juce::jmax (12, box.getWidth() - 20), box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }

        void drawComboBox (juce::Graphics& g, int width, int height, bool,
                           int, int, int, int, juce::ComboBox& box) override
        {
            const auto area = juce::Rectangle<float> (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f);
            g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
            g.fillRoundedRectangle (area, 5.0f);
            g.setColour (box.findColour (juce::ComboBox::outlineColourId));
            g.drawRoundedRectangle (area, 5.0f, 1.0f);

            juce::Path arrow;
            const float cx = (float) width - 10.5f;
            const float cy = (float) height * 0.5f;
            arrow.startNewSubPath (cx - 3.5f, cy - 1.5f);
            arrow.lineTo (cx, cy + 2.5f);
            arrow.lineTo (cx + 3.5f, cy - 1.5f);
            g.setColour (box.findColour (juce::ComboBox::arrowColourId));
            g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void drawTabButton (juce::TabBarButton& button, juce::Graphics& g, bool isMouseOver, bool isMouseDown) override
        {
            const auto area = button.getActiveArea().toFloat();
            const bool front = button.isFrontTab();

            g.setColour (front ? colours::panelLight : (isMouseOver ? colours::panel.brighter (0.08f) : colours::panel));
            g.fillRect (area);

            if (front)
            {
                g.setColour (colours::accent);
                g.fillRect (area.getX() + 6.0f, area.getBottom() - 2.5f, area.getWidth() - 12.0f, 2.5f);
            }

            g.setColour (front ? colours::text : (isMouseOver || isMouseDown ? colours::text.withAlpha (0.85f) : colours::textDim));
            g.setFont (uiFont (12.5f, front));
            g.drawText (button.getButtonText(), area.reduced (8.0f, 0.0f), juce::Justification::centred, false);
        }
    };
}
