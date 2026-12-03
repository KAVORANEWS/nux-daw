#include "MixerView.h"
#include "Meter.h"
#include "PluginWindow.h"

namespace nux
{
    //==============================================================================================
    //  One studio channel strip
    //==============================================================================================
    class MixerView::Strip : public juce::Component, private juce::Timer
    {
    public:
        Strip (MixerView& owner, Track& t) : mixer (owner), track (t), meter (t.peakL, t.peakR)
        {
            nameLabel.setText (t.name, juce::dontSendNotification);
            nameLabel.setFont (uiFont (12.5f, true));
            nameLabel.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (nameLabel);

            if (t.type == Track::Type::instrument)
            {
                instButton.setWantsKeyboardFocus (false);
                instButton.onClick = [this] { showSlotMenu (Track::PluginSlot::instrument); };
                addAndMakeVisible (instButton);
            }

            fxButton.setWantsKeyboardFocus (false);
            fxButton.onClick = [this] { showSlotMenu (Track::PluginSlot::effect); };
            addAndMakeVisible (fxButton);

            setupKnob (eqLow,     -12.0, 12.0, track.eqLow,     true,  colours::accent);
            setupKnob (eqMid,     -12.0, 12.0, track.eqMid,     true,  colours::accent);
            setupKnob (eqHigh,    -12.0, 12.0, track.eqHigh,    true,  colours::accent);
            setupKnob (pan,       -1.0,  1.0,  track.pan,       true,  colours::text);
            setupKnob (driveKnob,  0.0,  18.0, track.driveDb,   false, colours::warn);
            setupKnob (delayKnob,  0.0,  1.0,  track.delayMix,  false, colours::accent2);
            setupKnob (revKnob,    0.0,  1.0,  track.reverbMix, false, colours::accent2);
            setupKnob (compKnob,   0.0,  1.0,  track.compAmount,false, colours::warn);

            fader.setSliderStyle (juce::Slider::LinearVertical);
            fader.setRange (-60.0, 6.0, 0.1);
            fader.setSkewFactorFromMidPoint (-12.0);
            fader.setDoubleClickReturnValue (true, 0.0);
            fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.setColour (juce::Slider::trackColourId, t.colour);
            fader.setValue (track.volumeDb.load(), juce::dontSendNotification);
            fader.setWantsKeyboardFocus (false);
            fader.onValueChange = [this]
            {
                track.volumeDb = (float) fader.getValue();
                updateDbLabel();
            };
            addAndMakeVisible (fader);

            dbLabel.setJustificationType (juce::Justification::centred);
            dbLabel.setFont (uiFont (10.5f, true));
            dbLabel.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (dbLabel);
            updateDbLabel();

            addAndMakeVisible (meter);

            for (auto* b : { &muteButton, &soloButton, &armButton })
            {
                b->setClickingTogglesState (true);
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            muteButton.setColour (juce::TextButton::buttonOnColourId, colours::warn);
            muteButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
            soloButton.setColour (juce::TextButton::buttonOnColourId, colours::accent2);
            soloButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
            armButton.setColour  (juce::TextButton::buttonOnColourId, colours::record);

            muteButton.onClick = [this] { track.mute  = muteButton.getToggleState(); };
            soloButton.onClick = [this] { track.solo  = soloButton.getToggleState(); };
            armButton.onClick  = [this] { track.armed = armButton.getToggleState(); };

            startTimerHz (10);
            timerCallback();
        }

        ~Strip() override { stopTimer(); }

        Track& getTrack() const { return track; }

        void mouseDown (const juce::MouseEvent&) override
        {
            if (mixer.onSelectTrack)
                mixer.onSelectTrack (&track);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            const bool isLive = (mixer.engine.getLiveTrack() == &track);
            g.setColour (isLive ? colours::panelLight.darker (0.1f) : colours::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (track.colour);
            g.fillRoundedRectangle (r.withHeight (4.5f), 2.0f);
            g.setColour (isLive ? track.colour.withAlpha (0.7f) : colours::outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);

            g.setColour (colours::textDim);
            g.setFont (uiFont (8.5f, true));

            static const char* row1Labels[4] = { "LOW", "MID", "HIGH", "PAN" };
            static const char* row2Labels[4] = { "DRV", "COMP", "DLY", "REV" };

            for (int i = 0; i < 4; ++i)
            {
                g.drawText (row1Labels[i], knobRow1.getX() + i * knobW, knobRow1.getBottom() - 1, knobW, 10,
                            juce::Justification::centred);
                g.drawText (row2Labels[i], knobRow2.getX() + i * knobW, knobRow2.getBottom() - 1, knobW, 10,
                            juce::Justification::centred);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 7);
            r.removeFromTop (2);
            nameLabel.setBounds (r.removeFromTop (18));
            r.removeFromTop (2);

            if (track.type == Track::Type::instrument)
            {
                instButton.setBounds (r.removeFromTop (20));
                r.removeFromTop (2);
            }

            fxButton.setBounds (r.removeFromTop (20));
            r.removeFromTop (3);

            knobRow1 = r.removeFromTop (28);
            knobW = knobRow1.getWidth() / 4;
            {
                auto k = knobRow1;
                for (auto* s : { &eqLow, &eqMid, &eqHigh, &pan })
                    s->setBounds (k.removeFromLeft (knobW));
            }

            r.removeFromTop (10);

            knobRow2 = r.removeFromTop (28);
            {
                auto k = knobRow2;
                for (auto* s : { &driveKnob, &compKnob, &delayKnob, &revKnob })
                    s->setBounds (k.removeFromLeft (knobW));
            }

            r.removeFromTop (11);

            auto buttons = r.removeFromBottom (22);
            const int bw = buttons.getWidth() / 3;
            muteButton.setBounds (buttons.removeFromLeft (bw).reduced (1, 0));
            soloButton.setBounds (buttons.removeFromLeft (bw).reduced (1, 0));
            armButton.setBounds  (buttons.reduced (1, 0));
            r.removeFromBottom (3);

            dbLabel.setBounds (r.removeFromBottom (14));
            auto meterArea = r.removeFromRight (16).reduced (3, 0);
            meter.setBounds (meterArea);
            fader.setBounds (r);
        }

    private:
        void setupKnob (juce::Slider& s, double lo, double hi, std::atomic<float>& target,
                        bool bipolar, juce::Colour col)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRange (lo, hi, 0.01);
            s.setDoubleClickReturnValue (true, 0.0);
            s.setPopupDisplayEnabled (true, true, nullptr);
            s.setColour (juce::Slider::rotarySliderFillColourId, col);
            if (bipolar)
                s.getProperties().set ("bipolar", true);
            s.setValue (target.load(), juce::dontSendNotification);
            s.setWantsKeyboardFocus (false);
            s.onValueChange = [&s, &target] { target = (float) s.getValue(); };
            addAndMakeVisible (s);
        }

        void updateDbLabel()
        {
            const double v = fader.getValue();
            dbLabel.setText (v <= -59.5 ? juce::String ("-inf") : juce::String (v, 1) + " dB",
                             juce::dontSendNotification);
        }

        void showSlotMenu (Track::PluginSlot slot)
        {
            auto types = mixer.engine.knownPlugins.getTypes();
            juce::PopupMenu m;

            if (track.getPlugin (slot) != nullptr)
            {
                m.addItem (1, "Open VST3 Editor");
                m.addItem (2, "Remove Plugin");
                m.addSeparator();
            }

            if (slot == Track::PluginSlot::instrument)
            {
                m.addSectionHeader ("Built-in NUX Presets");
                for (int p = 0; p < SynthParams::kNumPresets; ++p)
                    m.addItem (500 + p, SynthParams::presetName (p), true,
                               track.getPlugin (slot) == nullptr && track.synthParams.presetIndex.load() == p);

                m.addSeparator();
                m.addSectionHeader ("VST3 Instruments");
                for (int i = 0; i < types.size(); ++i)
                    if (types.getReference (i).isInstrument)
                        m.addItem (1000 + i, types.getReference (i).name + "  -  " + types.getReference (i).manufacturerName);
            }
            else
            {
                m.addSectionHeader ("VST3 Insert Effects");
                for (int i = 0; i < types.size(); ++i)
                    if (! types.getReference (i).isInstrument)
                        m.addItem (1000 + i, types.getReference (i).name + "  -  " + types.getReference (i).manufacturerName);
            }

            m.addSeparator();
            m.addItem (3, "Scan / Manage VST3 Plugins...");

            juce::Component::SafePointer<Strip> safe (this);
            auto* targetBtn = (slot == Track::PluginSlot::instrument) ? &instButton : &fxButton;

            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (targetBtn),
                             [safe, types, slot] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;

                auto& s = *safe;
                auto& eng = s.mixer.engine;

                if (result == 1)
                {
                    PluginWindowManager::get().open (s.track, slot);
                }
                else if (result == 2)
                {
                    PluginWindowManager::get().close (&s.track, slot);
                    eng.removePlugin (s.track, slot);
                }
                else if (result == 3)
                {
                    if (s.mixer.onOpenPluginManager)
                        s.mixer.onOpenPluginManager();
                }
                else if (result >= 500 && result < 500 + SynthParams::kNumPresets)
                {
                    PluginWindowManager::get().close (&s.track, Track::PluginSlot::instrument);
                    eng.removePlugin (s.track, Track::PluginSlot::instrument);
                    s.track.synthParams.applyPreset (result - 500);
                    eng.sendChangeMessage();
                }
                else if (result >= 1000 && result - 1000 < types.size())
                {
                    PluginWindowManager::get().close (&s.track, slot);
                    const auto err = eng.loadPlugin (s.track, types.getReference (result - 1000), slot);

                    if (err.isNotEmpty())
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                "Could not load plugin", err);
                    else
                        PluginWindowManager::get().open (s.track, slot);
                }
            });
        }

        void timerCallback() override
        {
            muteButton.setToggleState (track.mute.load(), juce::dontSendNotification);
            soloButton.setToggleState (track.solo.load(), juce::dontSendNotification);
            armButton.setToggleState  (track.armed.load(), juce::dontSendNotification);

            if (nameLabel.getText() != track.name)
                nameLabel.setText (track.name, juce::dontSendNotification);

            if (track.type == Track::Type::instrument)
            {
                const juce::String instTxt = track.getPlugin (Track::PluginSlot::instrument) != nullptr
                                               ? track.getPlugin (Track::PluginSlot::instrument)->getName()
                                               : (track.synthParams.mode.load() == 1 ? "808 Drum Kit" : "NUX Poly Synth");
                if (instButton.getButtonText() != instTxt)
                    instButton.setButtonText (instTxt);
            }

            const juce::String fxTxt = track.getPlugin (Track::PluginSlot::effect) != nullptr
                                         ? track.getPlugin (Track::PluginSlot::effect)->getName()
                                         : "+ VST3 FX";
            if (fxButton.getButtonText() != fxTxt)
                fxButton.setButtonText (fxTxt);

            auto syncKnob = [] (juce::Slider& k, float val)
            {
                if (! k.isMouseButtonDown() && std::abs ((float) k.getValue() - val) > 0.02f)
                    k.setValue (val, juce::dontSendNotification);
            };

            syncKnob (eqLow,     track.eqLow.load());
            syncKnob (eqMid,     track.eqMid.load());
            syncKnob (eqHigh,    track.eqHigh.load());
            syncKnob (pan,       track.pan.load());
            syncKnob (driveKnob, track.driveDb.load());
            syncKnob (compKnob,  track.compAmount.load());
            syncKnob (delayKnob, track.delayMix.load());
            syncKnob (revKnob,   track.reverbMix.load());

            if (! fader.isMouseButtonDown() && std::abs ((float) fader.getValue() - track.volumeDb.load()) > 0.05f)
            {
                fader.setValue (track.volumeDb.load(), juce::dontSendNotification);
                updateDbLabel();
            }
        }

        MixerView& mixer;
        Track& track;

        juce::Label nameLabel, dbLabel;
        juce::TextButton instButton { "NUX Synth" }, fxButton { "+ VST3 FX" };
        juce::Slider eqLow, eqMid, eqHigh, pan;
        juce::Slider driveKnob, compKnob, delayKnob, revKnob;
        juce::Slider fader;
        juce::TextButton muteButton { "M" }, soloButton { "S" }, armButton { "R" };
        Meter meter;

        juce::Rectangle<int> knobRow1, knobRow2;
        int knobW = 30;
    };

    //==============================================================================================
    //  Master strip
    //==============================================================================================
    class MixerView::MasterStrip : public juce::Component, private juce::Timer
    {
    public:
        explicit MasterStrip (AudioEngine& e) : engine (e), meter (e.masterPeakL, e.masterPeakR)
        {
            title.setText ("MASTER", juce::dontSendNotification);
            title.setFont (uiFont (13.0f, true));
            title.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (title);

            limiterBtn.setClickingTogglesState (true);
            limiterBtn.setWantsKeyboardFocus (false);
            limiterBtn.setColour (juce::TextButton::buttonOnColourId, colours::accent2.darker (0.25f));
            limiterBtn.onClick = [this] { engine.masterLimiterOn = limiterBtn.getToggleState(); };
            addAndMakeVisible (limiterBtn);

            fader.setSliderStyle (juce::Slider::LinearVertical);
            fader.setRange (-60.0, 6.0, 0.1);
            fader.setSkewFactorFromMidPoint (-12.0);
            fader.setDoubleClickReturnValue (true, 0.0);
            fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.setColour (juce::Slider::trackColourId, colours::accent2);
            fader.setValue (engine.masterDb.load(), juce::dontSendNotification);
            fader.setWantsKeyboardFocus (false);
            fader.onValueChange = [this]
            {
                engine.masterDb = (float) fader.getValue();
                updateLabel();
            };
            addAndMakeVisible (fader);

            dbLabel.setJustificationType (juce::Justification::centred);
            dbLabel.setFont (uiFont (11.0f, true));
            dbLabel.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (dbLabel);
            updateLabel();

            addAndMakeVisible (meter);
            startTimerHz (10);
        }

        ~MasterStrip() override { stopTimer(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (colours::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (colours::accent2);
            g.fillRoundedRectangle (r.withHeight (4.5f), 2.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (7, 8);
            r.removeFromTop (2);
            title.setBounds (r.removeFromTop (20));
            r.removeFromTop (4);
            limiterBtn.setBounds (r.removeFromTop (22));
            r.removeFromTop (6);
            dbLabel.setBounds (r.removeFromBottom (16));
            r.removeFromBottom (4);
            meter.setBounds (r.removeFromRight (22).reduced (4, 0));
            fader.setBounds (r);
        }

    private:
        void updateLabel()
        {
            const double v = fader.getValue();
            dbLabel.setText (v <= -59.5 ? juce::String ("-inf") : juce::String (v, 1) + " dB",
                             juce::dontSendNotification);
        }

        void timerCallback() override
        {
            limiterBtn.setToggleState (engine.masterLimiterOn.load(), juce::dontSendNotification);

            if (! fader.isMouseButtonDown() && std::abs ((float) fader.getValue() - engine.masterDb.load()) > 0.05f)
            {
                fader.setValue (engine.masterDb.load(), juce::dontSendNotification);
                updateLabel();
            }
        }

        AudioEngine& engine;
        juce::Label title, dbLabel;
        juce::TextButton limiterBtn { "LIMITER" };
        juce::Slider fader;
        Meter meter;
    };

    //==============================================================================================
    MixerView::MixerView (AudioEngine& e) : engine (e)
    {
        master = std::make_unique<MasterStrip> (engine);
        addAndMakeVisible (*master);

        viewport.setViewedComponent (&stripHolder, false);
        viewport.setScrollBarsShown (false, true);
        viewport.setWantsKeyboardFocus (false);
        addAndMakeVisible (viewport);

        engine.addChangeListener (this);
        rebuild();
    }

    MixerView::~MixerView()
    {
        engine.removeChangeListener (this);
        viewport.setViewedComponent (nullptr, false);
    }

    void MixerView::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
    }

    void MixerView::resized()
    {
        auto r = getLocalBounds();
        master->setBounds (r.removeFromRight (stripWidth));
        viewport.setBounds (r);

        const int w = juce::jmax (viewport.getMaximumVisibleWidth(), strips.size() * stripWidth);
        const int h = viewport.getMaximumVisibleHeight();
        stripHolder.setSize (w, h);

        for (int i = 0; i < strips.size(); ++i)
            strips[i]->setBounds (i * stripWidth, 0, stripWidth, h);
    }

    void MixerView::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        syncStrips();
        for (auto* s : strips)
            s->repaint();
    }

    void MixerView::syncStrips()
    {
        bool same = (int) engine.tracks.size() == strips.size();

        for (int i = 0; same && i < strips.size(); ++i)
            same = &strips[i]->getTrack() == engine.tracks[(size_t) i].get();

        if (! same)
            rebuild();
    }

    void MixerView::rebuild()
    {
        strips.clear();

        for (auto& t : engine.tracks)
        {
            auto* s = new Strip (*this, *t);
            strips.add (s);
            stripHolder.addAndMakeVisible (s);
        }

        resized();
    }
}
