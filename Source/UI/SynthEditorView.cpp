#include "SynthEditorView.h"

namespace nux
{
    SynthEditorView::SynthEditorView (AudioEngine& e) : engine (e)
    {
        trackTitleLabel.setFont (uiFont (14.0f, true));
        trackTitleLabel.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (trackTitleLabel);

        modeCaption.setText ("Engine", juce::dontSendNotification);
        modeCaption.setFont (uiFont (11.5f, true));
        modeCaption.setColour (juce::Label::textColourId, colours::textDim);
        modeCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (modeCaption);

        modeBox.addItemList ({ "Poly Synth", "808 Drum Kit" }, 1);
        modeBox.setWantsKeyboardFocus (false);
        modeBox.onChange = [this]
        {
            if (auto* t = resolveTrack())
            {
                t->synthParams.mode = modeBox.getSelectedId() - 1;
                if (t->synthParams.mode.load() == 1)
                    t->stepPattern.setDefaultDrumPitches();
                else
                    t->stepPattern.setDefaultSynthPitches();
                syncFromTrack();
                engine.sendChangeMessage();
            }
        };
        addAndMakeVisible (modeBox);

        presetCaption.setText ("Preset", juce::dontSendNotification);
        presetCaption.setFont (uiFont (11.5f, true));
        presetCaption.setColour (juce::Label::textColourId, colours::textDim);
        presetCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (presetCaption);

        for (int i = 0; i < SynthParams::kNumPresets; ++i)
            presetBox.addItem (SynthParams::presetName (i), i + 1);
        presetBox.setWantsKeyboardFocus (false);
        presetBox.onChange = [this]
        {
            if (auto* t = resolveTrack())
            {
                t->synthParams.applyPreset (presetBox.getSelectedId() - 1);
                if (t->synthParams.mode.load() == 1)
                    t->stepPattern.setDefaultDrumPitches();
                else
                    t->stepPattern.setDefaultSynthPitches();
                syncFromTrack();
                engine.sendChangeMessage();
            }
        };
        addAndMakeVisible (presetBox);

        waveBox.addItemList ({ "Sine", "Saw", "Square", "Triangle", "SuperSaw (Unison)", "Pulse PWM", "FM Glass Keys" }, 1);
        waveBox.setWantsKeyboardFocus (false);
        waveBox.onChange = [this]
        {
            if (auto* t = resolveTrack())
            {
                t->synthParams.waveform = waveBox.getSelectedId() - 1;
                repaint();
            }
        };
        addAndMakeVisible (waveBox);

        filterTypeBox.addItemList ({ "Low-Pass 12dB", "Band-Pass", "High-Pass" }, 1);
        filterTypeBox.setWantsKeyboardFocus (false);
        filterTypeBox.onChange = [this]
        {
            if (auto* t = resolveTrack())
            {
                t->synthParams.filterType = filterTypeBox.getSelectedId() - 1;
                repaint();
            }
        };
        addAndMakeVisible (filterTypeBox);

        // Oscillator knobs
        initKnob (detuneKnob, "DETUNE", 0.0, 1.0, 0.01, colours::accent);
        initKnob (subKnob,    "SUB OSC", 0.0, 1.0, 0.01, colours::accent);
        initKnob (noiseKnob,  "NOISE", 0.0, 1.0, 0.01, colours::accent);

        detuneKnob.slider.onValueChange = [this] { if (auto* t = resolveTrack()) { t->synthParams.detune = (float) detuneKnob.slider.getValue(); repaint(); } };
        subKnob.slider.onValueChange    = [this] { if (auto* t = resolveTrack()) { t->synthParams.subLevel = (float) subKnob.slider.getValue(); repaint(); } };
        noiseKnob.slider.onValueChange  = [this] { if (auto* t = resolveTrack()) { t->synthParams.noiseLevel = (float) noiseKnob.slider.getValue(); repaint(); } };

        // Filter knobs
        initKnob (cutoffKnob, "CUTOFF", 40.0, 18000.0, 1.0, colours::accent2, false, 1400.0);
        initKnob (resKnob,    "RESO",   0.0,  0.92,    0.01, colours::accent2);
        initKnob (fltEnvKnob, "ENV MOD",-1.0, 1.0,     0.01, colours::accent2, true);

        cutoffKnob.slider.onValueChange = [this] { if (auto* t = resolveTrack()) { t->synthParams.cutoffHz = (float) cutoffKnob.slider.getValue(); repaint(); } };
        resKnob.slider.onValueChange    = [this] { if (auto* t = resolveTrack()) { t->synthParams.resonance = (float) resKnob.slider.getValue(); repaint(); } };
        fltEnvKnob.slider.onValueChange = [this] { if (auto* t = resolveTrack()) { t->synthParams.filterEnvAmt = (float) fltEnvKnob.slider.getValue(); repaint(); } };

        // ADSR knobs
        initKnob (attackKnob,  "ATTACK",  0.001, 2.0, 0.001, colours::warn, false, 0.15);
        initKnob (decayKnob,   "DECAY",   0.005, 2.5, 0.005, colours::warn, false, 0.30);
        initKnob (sustainKnob, "SUSTAIN", 0.0,   1.0, 0.01,  colours::warn);
        initKnob (releaseKnob, "RELEASE", 0.005, 3.0, 0.005, colours::warn, false, 0.35);

        attackKnob.slider.onValueChange  = [this] { if (auto* t = resolveTrack()) { t->synthParams.attack  = (float) attackKnob.slider.getValue();  repaint(); } };
        decayKnob.slider.onValueChange   = [this] { if (auto* t = resolveTrack()) { t->synthParams.decay   = (float) decayKnob.slider.getValue();   repaint(); } };
        sustainKnob.slider.onValueChange = [this] { if (auto* t = resolveTrack()) { t->synthParams.sustain = (float) sustainKnob.slider.getValue(); repaint(); } };
        releaseKnob.slider.onValueChange = [this] { if (auto* t = resolveTrack()) { t->synthParams.release = (float) releaseKnob.slider.getValue(); repaint(); } };

        // FX knobs
        initKnob (driveKnob,  "DRIVE",  0.0, 18.0, 0.1,  colours::record);
        initKnob (compKnob,   "PUNCH",  0.0, 1.0,  0.01, colours::warn);
        initKnob (delayKnob,  "DELAY",  0.0, 1.0,  0.01, colours::accent2);
        initKnob (reverbKnob, "REVERB", 0.0, 1.0,  0.01, colours::accent2);

        driveKnob.slider.onValueChange  = [this] { if (auto* t = resolveTrack()) t->driveDb    = (float) driveKnob.slider.getValue(); };
        compKnob.slider.onValueChange   = [this] { if (auto* t = resolveTrack()) t->compAmount = (float) compKnob.slider.getValue(); };
        delayKnob.slider.onValueChange  = [this] { if (auto* t = resolveTrack()) t->delayMix   = (float) delayKnob.slider.getValue(); };
        reverbKnob.slider.onValueChange = [this] { if (auto* t = resolveTrack()) t->reverbMix  = (float) reverbKnob.slider.getValue(); };

        // 8 Live Trigger Pads
        for (size_t i = 0; i < triggerPads.size(); ++i)
        {
            auto& btn = triggerPads[i];
            btn.setWantsKeyboardFocus (false);
            btn.setColour (juce::TextButton::buttonColourId, colours::panelLight.brighter (0.06f));
            btn.onStateChange = [this, i]
            {
                auto* t = resolveTrack();
                if (t == nullptr)
                    return;

                engine.setLiveTrack (t);
                const bool drum = (t->synthParams.mode.load() == 1);
                static constexpr int drumNotes[8]  = { 36, 38, 39, 42, 46, 41, 37, 49 };
                static constexpr int synthNotes[8] = { 60, 62, 63, 65, 67, 68, 70, 72 };
                const int note = drum ? drumNotes[i] : synthNotes[i];

                if (triggerPads[i].isDown())
                {
                    if (heldPadNote != note)
                    {
                        if (heldPadNote >= 0)
                            engine.keyboardState.noteOff (1, heldPadNote, 0.0f);
                        heldPadNote = note;
                        engine.keyboardState.noteOn (1, note, 0.88f);
                    }
                }
                else if (heldPadNote == note)
                {
                    engine.keyboardState.noteOff (1, heldPadNote, 0.0f);
                    heldPadNote = -1;
                }
            };
            addAndMakeVisible (btn);
        }

        engine.addChangeListener (this);
        syncFromTrack();
        startTimerHz (12);
    }

    SynthEditorView::~SynthEditorView()
    {
        stopTimer();
        engine.removeChangeListener (this);
    }

    void SynthEditorView::initKnob (LabeledKnob& k, const juce::String& title, double lo, double hi,
                                    double step, juce::Colour col, bool bipolar, double skewMid)
    {
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.slider.setRange (lo, hi, step);
        if (skewMid > lo && skewMid < hi)
            k.slider.setSkewFactorFromMidPoint (skewMid);
        if (bipolar)
            k.slider.getProperties().set ("bipolar", true);
        k.slider.setPopupDisplayEnabled (true, true, nullptr);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, col);
        k.slider.setWantsKeyboardFocus (false);
        addAndMakeVisible (k.slider);

        k.caption.setText (title, juce::dontSendNotification);
        k.caption.setFont (uiFont (9.5f, true));
        k.caption.setColour (juce::Label::textColourId, colours::textDim);
        k.caption.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (k.caption);
    }

    void SynthEditorView::setTargetTrack (Track* t)
    {
        explicitTrack = t;
        syncFromTrack();
    }

    Track* SynthEditorView::resolveTrack() const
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

    void SynthEditorView::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        syncFromTrack();
    }

    void SynthEditorView::timerCallback()
    {
        syncFromTrack();
    }

    void SynthEditorView::syncFromTrack()
    {
        auto* t = resolveTrack();
        const bool has = (t != nullptr);

        for (auto* c : getChildren())
            if (c != &trackTitleLabel)
                c->setVisible (has);

        if (! has)
        {
            trackTitleLabel.setText ("Add or select a Synth / Drum track to open the NUX Instrument Rack.",
                                     juce::dontSendNotification);
            repaint();
            return;
        }

        const bool drum = (t->synthParams.mode.load() == 1);
        trackTitleLabel.setText (t->name + (drum ? "   •   808 Studio Drum Kit" : "   •   NUX Polyphonic Synth"),
                                 juce::dontSendNotification);

        modeBox.setSelectedId (t->synthParams.mode.load() + 1, juce::dontSendNotification);
        presetBox.setSelectedId (t->synthParams.presetIndex.load() + 1, juce::dontSendNotification);
        waveBox.setSelectedId (t->synthParams.waveform.load() + 1, juce::dontSendNotification);
        filterTypeBox.setSelectedId (t->synthParams.filterType.load() + 1, juce::dontSendNotification);

        auto sync = [] (LabeledKnob& k, float v)
        {
            if (! k.slider.isMouseButtonDown() && std::abs ((float) k.slider.getValue() - v) > 1.0e-3f)
                k.slider.setValue (v, juce::dontSendNotification);
        };

        sync (detuneKnob,  t->synthParams.detune.load());
        sync (subKnob,     t->synthParams.subLevel.load());
        sync (noiseKnob,   t->synthParams.noiseLevel.load());
        sync (cutoffKnob,  t->synthParams.cutoffHz.load());
        sync (resKnob,     t->synthParams.resonance.load());
        sync (fltEnvKnob,  t->synthParams.filterEnvAmt.load());
        sync (attackKnob,  t->synthParams.attack.load());
        sync (decayKnob,   t->synthParams.decay.load());
        sync (sustainKnob, t->synthParams.sustain.load());
        sync (releaseKnob, t->synthParams.release.load());
        sync (driveKnob,   t->driveDb.load());
        sync (compKnob,    t->compAmount.load());
        sync (delayKnob,   t->delayMix.load());
        sync (reverbKnob,  t->reverbMix.load());

        static constexpr const char* synthPadLabels[8] = { "C4", "D4", "Eb4", "F4", "G4", "Ab4", "Bb4", "C5" };
        for (size_t i = 0; i < triggerPads.size(); ++i)
        {
            const juce::String lbl = drum ? StepPattern::drumRowName ((int) i) : synthPadLabels[i];
            if (triggerPads[i].getButtonText() != lbl)
                triggerPads[i].setButtonText (lbl);
        }

        repaint();
    }

    void SynthEditorView::resized()
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (34).reduced (10, 4);

        presetBox.setBounds     (bar.removeFromRight (185));
        presetCaption.setBounds (bar.removeFromRight (52));
        bar.removeFromRight (10);
        modeBox.setBounds       (bar.removeFromRight (130));
        modeCaption.setBounds   (bar.removeFromRight (54));
        trackTitleLabel.setBounds (bar);

        auto body = r.reduced (10, 8);
        const int gap = 8;
        const int cardW = (body.getWidth() - gap * 3) / 4;

        oscCard    = body.removeFromLeft (cardW); body.removeFromLeft (gap);
        filterCard = body.removeFromLeft (cardW); body.removeFromLeft (gap);
        adsrCard   = body.removeFromLeft (cardW); body.removeFromLeft (gap);
        fxPadCard  = body;

        auto layoutKnobRow = [] (juce::Rectangle<int> row, std::initializer_list<LabeledKnob*> list)
        {
            const int count = (int) list.size();
            const int w = row.getWidth() / juce::jmax (1, count);
            for (auto* k : list)
            {
                auto cell = row.removeFromLeft (w);
                k->caption.setBounds (cell.removeFromBottom (13));
                k->slider.setBounds (cell.reduced (2, 0));
            }
        };

        // 1. Oscillator Card
        {
            auto c = oscCard.reduced (10, 8);
            c.removeFromTop (18);
            waveBox.setBounds (c.removeFromTop (24));
            c.removeFromTop (6);
            auto knobs = c.removeFromBottom (66);
            layoutKnobRow (knobs, { &detuneKnob, &subKnob, &noiseKnob });
            oscGraphRect = c.reduced (0, 4).toFloat();
        }

        // 2. Filter Card
        {
            auto c = filterCard.reduced (10, 8);
            c.removeFromTop (18);
            filterTypeBox.setBounds (c.removeFromTop (24));
            c.removeFromTop (6);
            auto knobs = c.removeFromBottom (66);
            layoutKnobRow (knobs, { &cutoffKnob, &resKnob, &fltEnvKnob });
            filterGraphRect = c.reduced (0, 4).toFloat();
        }

        // 3. ADSR Card
        {
            auto c = adsrCard.reduced (10, 8);
            c.removeFromTop (20);
            auto knobs = c.removeFromBottom (66);
            layoutKnobRow (knobs, { &attackKnob, &decayKnob, &sustainKnob, &releaseKnob });
            adsrGraphRect = c.reduced (0, 6).toFloat();
        }

        // 4. Channel FX + 8 Live Trigger Pads Card
        {
            auto c = fxPadCard.reduced (10, 8);
            c.removeFromTop (20);
            auto fxRow = c.removeFromTop (64);
            layoutKnobRow (fxRow, { &driveKnob, &compKnob, &delayKnob, &reverbKnob });
            c.removeFromTop (8);

            const int padCols = 4;
            const int padRows = 2;
            const int pw = (c.getWidth() - (padCols - 1) * 4) / padCols;
            const int ph = juce::jmax (24, (c.getHeight() - (padRows - 1) * 4) / padRows);

            for (int pr = 0; pr < padRows; ++pr)
            {
                for (int pc = 0; pc < padCols; ++pc)
                {
                    const size_t idx = (size_t) (pr * padCols + pc);
                    triggerPads[idx].setBounds (c.getX() + pc * (pw + 4),
                                                c.getY() + pr * (ph + 4),
                                                pw, ph);
                }
            }
        }
    }

    void SynthEditorView::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRect (0, 0, getWidth(), 34);
        g.setColour (colours::outline);
        g.drawHorizontalLine (33, 0.0f, (float) getWidth());

        auto* t = resolveTrack();
        if (t == nullptr)
            return;

        auto drawCard = [&] (juce::Rectangle<int> rect, const char* title, juce::Colour accentCol)
        {
            auto rf = rect.toFloat();
            g.setColour (colours::panel);
            g.fillRoundedRectangle (rf, 7.0f);
            g.setColour (accentCol);
            g.fillRoundedRectangle (rf.withHeight (3.5f), 2.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (rf, 7.0f, 1.0f);

            g.setColour (colours::text);
            g.setFont (uiFont (11.0f, true));
            g.drawText (title, rect.getX() + 10, rect.getY() + 6, rect.getWidth() - 20, 16,
                        juce::Justification::centredLeft);
        };

        drawCard (oscCard,    "OSCILLATOR",             colours::accent);
        drawCard (filterCard, "RESONANT SVF FILTER",    colours::accent2);
        drawCard (adsrCard,   "AMP ADSR ENVELOPE",      colours::warn);
        drawCard (fxPadCard,  "STUDIO FX  &  LIVE PADS", colours::record);

        drawOscPreview    (g, oscGraphRect,    *t);
        drawFilterPreview (g, filterGraphRect, *t);
        drawAdsrPreview   (g, adsrGraphRect,   *t);
    }

    void SynthEditorView::drawOscPreview (juce::Graphics& g, juce::Rectangle<float> area, const Track& t) const
    {
        if (area.getHeight() < 20.0f)
            return;

        g.setColour (colours::background);
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);

        const int wave = t.synthParams.waveform.load();
        const float det = t.synthParams.detune.load();
        juce::Path p;

        const int steps = juce::jmax (32, (int) area.getWidth());
        for (int i = 0; i <= steps; ++i)
        {
            const double ph = (double) i / (double) steps * 2.0;
            const double f  = ph - std::floor (ph);
            double yVal = 0.0;

            switch (wave)
            {
                case 0: yVal = std::sin (juce::MathConstants<double>::twoPi * f); break;
                case 1: yVal = 2.0 * f - 1.0; break;
                case 2: yVal = f < 0.5 ? 0.85 : -0.85; break;
                case 3: yVal = 4.0 * std::abs (f - 0.5) - 1.0; break;
                case 4:
                {
                    const double f2 = std::fmod (ph * (1.0 + det * 0.08), 1.0);
                    const double f3 = std::fmod (ph * (1.0 - det * 0.06) + 2.0, 1.0);
                    yVal = ((2.0 * f - 1.0) + (2.0 * f2 - 1.0) * 0.7 + (2.0 * f3 - 1.0) * 0.7) * 0.45;
                    break;
                }
                case 5: yVal = f < 0.25 ? 0.85 : -0.85; break;
                default:
                    yVal = std::sin (juce::MathConstants<double>::twoPi * f
                                     + 1.8 * std::sin (juce::MathConstants<double>::twoPi * f * 2.0));
                    break;
            }

            const float px = area.getX() + (float) i / (float) steps * area.getWidth();
            const float py = area.getCentreY() - (float) yVal * (area.getHeight() * 0.36f);
            if (i == 0) p.startNewSubPath (px, py);
            else        p.lineTo (px, py);
        }

        g.setColour (colours::accent);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

    void SynthEditorView::drawFilterPreview (juce::Graphics& g, juce::Rectangle<float> area, const Track& t) const
    {
        if (area.getHeight() < 20.0f)
            return;

        g.setColour (colours::background);
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);

        const float cut = t.synthParams.cutoffHz.load();
        const float res = t.synthParams.resonance.load();
        const int mode  = t.synthParams.filterType.load();
        const float cutNorm = std::log (cut / 40.0f) / std::log (18000.0f / 40.0f);

        juce::Path p;
        const int steps = juce::jmax (32, (int) area.getWidth());

        for (int i = 0; i <= steps; ++i)
        {
            const float xNorm = (float) i / (float) steps;
            const float d = xNorm - cutNorm;
            float mag = 0.5f;

            if (mode == 0) // LP
                mag = 1.0f / (1.0f + std::exp (d * 14.0f));
            else if (mode == 2) // HP
                mag = 1.0f / (1.0f + std::exp (-d * 14.0f));
            else // BP
                mag = std::exp (-d * d * 48.0f);

            mag += res * 0.45f * std::exp (-d * d * 120.0f);
            mag = juce::jlimit (0.04f, 1.25f, mag);

            const float px = area.getX() + xNorm * area.getWidth();
            const float py = area.getBottom() - 6.0f - (mag / 1.3f) * (area.getHeight() - 12.0f);
            if (i == 0) p.startNewSubPath (px, py);
            else        p.lineTo (px, py);
        }

        g.setColour (colours::accent2);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

    void SynthEditorView::drawAdsrPreview (juce::Graphics& g, juce::Rectangle<float> area, const Track& t) const
    {
        if (area.getHeight() < 20.0f)
            return;

        g.setColour (colours::background);
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);

        const float a = juce::jlimit (0.02f, 0.30f, t.synthParams.attack.load() * 0.25f + 0.04f);
        const float d = juce::jlimit (0.04f, 0.28f, t.synthParams.decay.load() * 0.20f + 0.05f);
        const float s = juce::jlimit (0.0f,  1.0f,  t.synthParams.sustain.load());
        const float rel = juce::jlimit (0.04f, 0.30f, t.synthParams.release.load() * 0.18f + 0.05f);

        const float x0 = area.getX() + 6.0f;
        const float w  = area.getWidth() - 12.0f;
        const float yBot = area.getBottom() - 6.0f;
        const float yTop = area.getY() + 8.0f;
        const float ySus = yBot - s * (yBot - yTop);

        const float xA = x0 + a * w;
        const float xD = xA + d * w;
        const float xS = juce::jmax (xD + 12.0f, x0 + w * (1.0f - rel));
        const float xR = x0 + w;

        juce::Path p;
        p.startNewSubPath (x0, yBot);
        p.lineTo (xA, yTop);
        p.lineTo (xD, ySus);
        p.lineTo (xS, ySus);
        p.lineTo (xR, yBot);

        juce::Path fill (p);
        fill.closeSubPath();
        g.setColour (colours::warn.withAlpha (0.15f));
        g.fillPath (fill);

        g.setColour (colours::warn);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }
}
