#include "StepSequencerView.h"

namespace nux
{
    StepSequencerView::StepSequencerView (AudioEngine& e) : engine (e)
    {
        titleLabel.setFont (uiFont (13.5f, true));
        titleLabel.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (titleLabel);

        stepsBox.addItemList ({ "16 Steps", "32 Steps" }, 1);
        stepsBox.setSelectedId (1, juce::dontSendNotification);
        stepsBox.setWantsKeyboardFocus (false);
        stepsBox.onChange = [this]
        {
            if (auto* t = resolveTrack())
            {
                const juce::ScopedLock sl (engine.lock);
                t->stepPattern.numSteps = (stepsBox.getSelectedId() == 2) ? 32 : 16;
                repaint();
            }
        };
        addAndMakeVisible (stepsBox);

        swingCaption.setText ("Swing", juce::dontSendNotification);
        swingCaption.setFont (uiFont (11.0f, true));
        swingCaption.setColour (juce::Label::textColourId, colours::textDim);
        swingCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (swingCaption);

        swingSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        swingSlider.setRange (0.0, 60.0, 1.0);
        swingSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 20);
        swingSlider.setTextValueSuffix ("%");
        swingSlider.setWantsKeyboardFocus (false);
        swingSlider.onValueChange = [this]
        {
            if (auto* t = resolveTrack())
                t->stepPattern.swing = (float) (swingSlider.getValue() * 0.01);
        };
        addAndMakeVisible (swingSlider);

        grooveBox.addItem ("Groove Presets...", 1);
        grooveBox.addItem ("Four-on-the-Floor", 2);
        grooveBox.addItem ("Trap 808 Bounce",   3);
        grooveBox.addItem ("Boom-Bap Lo-Fi",    4);
        grooveBox.addItem ("Synthwave Arp",     5);
        grooveBox.setSelectedId (1, juce::dontSendNotification);
        grooveBox.setWantsKeyboardFocus (false);
        grooveBox.onChange = [this]
        {
            const int id = grooveBox.getSelectedId();
            if (id >= 2)
            {
                if (auto* t = resolveTrack())
                {
                    engine.pushUndoState ("Load Step Groove");
                    {
                        const juce::ScopedLock sl (engine.lock);
                        t->stepPattern.loadPreset (id - 1, t->synthParams.mode.load() == 1);
                    }
                    syncControls();
                    repaint();
                }
                grooveBox.setSelectedId (1, juce::dontSendNotification);
            }
        };
        addAndMakeVisible (grooveBox);

        liveButton.setClickingTogglesState (true);
        liveButton.setWantsKeyboardFocus (false);
        liveButton.setColour (juce::TextButton::buttonOnColourId, colours::accent2.darker (0.2f));
        liveButton.onClick = [this]
        {
            if (auto* t = resolveTrack())
                t->stepPattern.livePlay = liveButton.getToggleState();
        };
        addAndMakeVisible (liveButton);

        commitButton.setWantsKeyboardFocus (false);
        commitButton.setColour (juce::TextButton::buttonColourId, colours::accent);
        commitButton.onClick = [this]
        {
            if (auto* t = resolveTrack())
            {
                engine.pushUndoState ("Write Step Pattern to Timeline");
                const int bpb = juce::jmax (1, engine.beatsPerBar.load());
                const double posB = std::floor (engine.getPositionBeats() / bpb) * bpb;
                if (auto clip = engine.commitStepPatternToClip (*t, posB, 2))
                {
                    if (onClipCommitted)
                        onClipCommitted (t, clip);
                }
            }
        };
        addAndMakeVisible (commitButton);

        clearButton.setWantsKeyboardFocus (false);
        clearButton.onClick = [this]
        {
            if (auto* t = resolveTrack())
            {
                engine.pushUndoState ("Clear Step Pattern");
                {
                    const juce::ScopedLock sl (engine.lock);
                    t->stepPattern.clear();
                }
                repaint();
            }
        };
        addAndMakeVisible (clearButton);

        engine.addChangeListener (this);
        syncControls();
        startTimerHz (25);
    }

    StepSequencerView::~StepSequencerView()
    {
        stopTimer();
        engine.removeChangeListener (this);
    }

    void StepSequencerView::setTargetTrack (Track* t)
    {
        explicitTrack = t;
        syncControls();
    }

    Track* StepSequencerView::resolveTrack() const
    {
        if (explicitTrack != nullptr && engine.indexOfTrack (explicitTrack) >= 0
            && explicitTrack->type == Track::Type::instrument)
            return explicitTrack;

        if (auto* live = engine.getLiveTrack())
            if (engine.indexOfTrack (live) >= 0)
                return live;

        for (auto& t : engine.tracks)
            if (t->type == Track::Type::instrument)
                return t.get();

        return nullptr;
    }

    void StepSequencerView::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        syncControls();
    }

    void StepSequencerView::syncControls()
    {
        auto* t = resolveTrack();
        const bool has = (t != nullptr);

        for (auto* c : getChildren())
            if (c != &titleLabel)
                c->setVisible (has);

        if (! has)
        {
            titleLabel.setText ("Select or add a Synth / Drum track to program beats in the Step Sequencer.",
                                juce::dontSendNotification);
            repaint();
            return;
        }

        titleLabel.setText (t->name + "   •   Step Sequencer   (Click = On/Off   •   Shift+Click = Accent/Ghost)",
                            juce::dontSendNotification);

        stepsBox.setSelectedId (t->stepPattern.numSteps > 16 ? 2 : 1, juce::dontSendNotification);
        if (! swingSlider.isMouseButtonDown())
            swingSlider.setValue (t->stepPattern.swing * 100.0f, juce::dontSendNotification);
        liveButton.setToggleState (t->stepPattern.livePlay, juce::dontSendNotification);
        repaint();
    }

    void StepSequencerView::timerCallback()
    {
        auto* t = resolveTrack();
        int step = -1;

        if (t != nullptr && engine.isPlaying())
        {
            const int nSteps = juce::jlimit (1, StepPattern::kMaxSteps, t->stepPattern.numSteps);
            const double beat = engine.getPositionBeats();
            step = ((int) std::floor (beat * 4.0)) % nSteps;
        }

        if (step != activeStep)
        {
            activeStep = step;
            repaint (gridArea);
        }
    }

    void StepSequencerView::resized()
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (34).reduced (10, 4);

        clearButton.setBounds  (bar.removeFromRight (54));
        bar.removeFromRight (6);
        commitButton.setBounds (bar.removeFromRight (128));
        bar.removeFromRight (6);
        liveButton.setBounds   (bar.removeFromRight (78));
        bar.removeFromRight (8);
        grooveBox.setBounds    (bar.removeFromRight (146));
        bar.removeFromRight (8);
        swingSlider.setBounds  (bar.removeFromRight (126));
        swingCaption.setBounds (bar.removeFromRight (44));
        bar.removeFromRight (8);
        stepsBox.setBounds     (bar.removeFromRight (86));
        bar.removeFromRight (8);
        titleLabel.setBounds   (bar);

        gridArea = r.reduced (10, 8);
    }

    void StepSequencerView::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRect (0, 0, getWidth(), 34);
        g.setColour (colours::outline);
        g.drawHorizontalLine (33, 0.0f, (float) getWidth());

        auto* t = resolveTrack();
        if (t == nullptr || gridArea.isEmpty())
            return;

        const bool drum = (t->synthParams.mode.load() == 1);
        const int steps = juce::jlimit (1, StepPattern::kMaxSteps, t->stepPattern.numSteps);
        const int rows  = StepPattern::kNumRows;

        const float rowH  = (float) gridArea.getHeight() / (float) rows;
        const float padsX = (float) (gridArea.getX() + labelColWidth);
        const float padsW = (float) (gridArea.getWidth() - labelColWidth);
        const float stepW = padsW / (float) steps;

        for (int r = 0; r < rows; ++r)
        {
            const float y = (float) gridArea.getY() + (float) r * rowH;

            // Row header button
            juce::Rectangle<float> lblRect ((float) gridArea.getX(), y + 1.5f, (float) labelColWidth - 6.0f, rowH - 3.0f);
            g.setColour (colours::panel);
            g.fillRoundedRectangle (lblRect, 4.0f);
            g.setColour (t->colour.withAlpha (0.85f));
            g.fillRoundedRectangle (lblRect.withWidth (4.0f), 2.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (lblRect, 4.0f, 1.0f);

            const juce::String rowName = drum
                                           ? juce::String (StepPattern::drumRowName (r))
                                           : juce::MidiMessage::getMidiNoteName (t->stepPattern.pitches[(size_t) r], true, true, 3);
            g.setColour (colours::text);
            g.setFont (uiFont (10.5f, true));
            g.drawText (rowName, lblRect.toNearestInt().withTrimmedLeft (8), juce::Justification::centredLeft, true);

            // Step cells
            for (int s = 0; s < steps; ++s)
            {
                const float x = padsX + (float) s * stepW;
                juce::Rectangle<float> cell (x + 1.5f, y + 1.5f, stepW - 3.0f, rowH - 3.0f);

                const float vel = t->stepPattern.grid[(size_t) r][(size_t) s];
                const bool groupAlt = ((s / 4) % 2 == 1);
                const bool isPlayStep = (s == activeStep);

                if (vel > 0.01f)
                {
                    const auto padCol = t->colour.withMultipliedBrightness (0.65f + 0.55f * vel);
                    g.setColour (padCol);
                    g.fillRoundedRectangle (cell, 4.0f);

                    // Velocity inner bar
                    const float barH = juce::jmax (2.5f, (cell.getHeight() - 4.0f) * vel);
                    g.setColour (juce::Colours::white.withAlpha (0.32f));
                    g.fillRoundedRectangle (cell.getX() + 2.0f, cell.getBottom() - 2.0f - barH,
                                            cell.getWidth() - 4.0f, barH, 2.0f);
                }
                else
                {
                    g.setColour (groupAlt ? colours::panelLight : colours::panel);
                    g.fillRoundedRectangle (cell, 4.0f);
                }

                g.setColour (isPlayStep ? juce::Colours::white : (vel > 0.01f ? t->colour.brighter (0.4f) : colours::outline));
                g.drawRoundedRectangle (cell, 4.0f, isPlayStep ? 1.8f : 1.0f);
            }
        }
    }

    void StepSequencerView::mouseDown (const juce::MouseEvent& e)
    {
        auto* t = resolveTrack();
        if (t == nullptr || ! gridArea.contains (e.getPosition()))
            return;

        const int rows = StepPattern::kNumRows;
        const float rowH = (float) gridArea.getHeight() / (float) rows;
        const int r = juce::jlimit (0, rows - 1, (int) ((float) (e.y - gridArea.getY()) / rowH));

        // Audition row pitch when clicking the left label column
        if (e.x < gridArea.getX() + labelColWidth)
        {
            engine.setLiveTrack (t);
            auditionNote = juce::jlimit (0, 127, t->stepPattern.pitches[(size_t) r]);
            engine.keyboardState.noteOn (1, auditionNote, 0.85f);
            return;
        }

        const int steps = juce::jlimit (1, StepPattern::kMaxSteps, t->stepPattern.numSteps);
        const float padsX = (float) (gridArea.getX() + labelColWidth);
        const float stepW = (float) (gridArea.getWidth() - labelColWidth) / (float) steps;
        const int s = juce::jlimit (0, steps - 1, (int) (((float) e.x - padsX) / stepW));

        {
            const juce::ScopedLock sl (engine.lock);
            float& cell = t->stepPattern.grid[(size_t) r][(size_t) s];

            if (e.mods.isPopupMenu())
            {
                cell = 0.0f;
            }
            else if (e.mods.isShiftDown())
            {
                if (cell <= 0.01f)      cell = 0.78f;
                else if (cell < 0.90f && cell > 0.60f) cell = 1.0f;
                else if (cell >= 0.90f) cell = 0.42f;
                else                    cell = 0.78f;
            }
            else
            {
                cell = (cell > 0.01f) ? 0.0f : 0.80f;
            }

            if (cell > 0.01f)
            {
                engine.setLiveTrack (t);
                auditionNote = juce::jlimit (0, 127, t->stepPattern.pitches[(size_t) r]);
                engine.keyboardState.noteOn (1, auditionNote, cell);
            }
        }

        repaint (gridArea);
    }

    void StepSequencerView::mouseUp (const juce::MouseEvent&)
    {
        if (auditionNote >= 0)
        {
            engine.keyboardState.noteOff (1, auditionNote, 0.0f);
            auditionNote = -1;
        }
    }
}
