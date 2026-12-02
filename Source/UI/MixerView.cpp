#include "MixerView.h"
#include "Meter.h"
#include "PluginWindow.h"

namespace nux
{
    //==============================================================================================
    //  One channel strip
    //==============================================================================================
    class MixerView::Strip : public juce::Component, private juce::Timer
    {
    public:
        Strip (MixerView& owner, Track& t) : mixer (owner), track (t), meter (t.peakL, t.peakR)
        {
            nameLabel.setText (t.name, juce::dontSendNotification);
            nameLabel.setFont (uiFont (13.0f, true));
            nameLabel.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (nameLabel);

            fxButton.setWantsKeyboardFocus (false);
            fxButton.onClick = [this] { showPluginMenu(); };
            addAndMakeVisible (fxButton);

            if (t.type == Track::Type::instrument)
            {
                waveBox.addItemList ({ "Sine", "Saw", "Square", "Triangle" }, 1);
                waveBox.setSelectedId (t.synthParams.waveform.load() + 1, juce::dontSendNotification);
                waveBox.setWantsKeyboardFocus (false);
                waveBox.onChange = [this] { track.synthParams.waveform = waveBox.getSelectedId() - 1; };
                addAndMakeVisible (waveBox);
            }

            setupKnob (eqLow,  -12.0, 12.0, track.eqLow);
            setupKnob (eqMid,  -12.0, 12.0, track.eqMid);
            setupKnob (eqHigh, -12.0, 12.0, track.eqHigh);
            setupKnob (pan,    -1.0,  1.0,  track.pan);
            pan.getProperties().set ("bipolar", true);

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
            dbLabel.setFont (uiFont (11.0f));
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
            armButton.setColour (juce::TextButton::buttonOnColourId, colours::record);

            muteButton.onClick = [this] { track.mute = muteButton.getToggleState(); };
            soloButton.onClick = [this] { track.solo = soloButton.getToggleState(); };
            armButton.onClick  = [this] { track.armed = armButton.getToggleState(); };

            startTimerHz (8);
            timerCallback();
        }

        ~Strip() override { stopTimer(); }

        Track& getTrack() const { return track; }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (colours::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (track.colour);
            g.fillRoundedRectangle (r.withHeight (4.0f), 2.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);

            g.setColour (colours::textDim);
            g.setFont (uiFont (9.0f, true));
            for (int i = 0; i < 4; ++i)
            {
                static const char* captions[] = { "LOW", "MID", "HIGH", "PAN" };
                g.drawText (captions[i], knobRow.getX() + i * knobW, knobRow.getBottom() - 2, knobW, 11,
                            juce::Justification::centred);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (7, 8);
            r.removeFromTop (2);
            nameLabel.setBounds (r.removeFromTop (20));
            r.removeFromTop (3);
            fxButton.setBounds (r.removeFromTop (22));
            r.removeFromTop (3);

            if (track.type == Track::Type::instrument)
                waveBox.setBounds (r.removeFromTop (22));
            else
                r.removeFromTop (0);

            r.removeFromTop (4);

            knobRow = r.removeFromTop (34);
            knobW = knobRow.getWidth() / 4;
            auto k = knobRow;
            for (auto* s : { &eqLow, &eqMid, &eqHigh, &pan })
                s->setBounds (k.removeFromLeft (knobW));

            r.removeFromTop (14);

            auto buttons = r.removeFromBottom (24);
            const int bw = buttons.getWidth() / 3;
            muteButton.setBounds (buttons.removeFromLeft (bw).reduced (1));
            soloButton.setBounds (buttons.removeFromLeft (bw).reduced (1));
            armButton.setBounds (buttons.reduced (1));
            r.removeFromBottom (4);

            dbLabel.setBounds (r.removeFromBottom (16));
            auto meterArea = r.removeFromRight (16).reduced (3, 0);
            meter.setBounds (meterArea);
            fader.setBounds (r);
        }

    private:
        void setupKnob (juce::Slider& s, double lo, double hi, std::atomic<float>& target)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRange (lo, hi, 0.01);
            s.setDoubleClickReturnValue (true, 0.0);
            s.setPopupDisplayEnabled (true, true, nullptr);
            s.setValue (target.load(), juce::dontSendNotification);
            s.setWantsKeyboardFocus (false);
            s.onValueChange = [&s, &target] { target = (float) s.getValue(); };
            addAndMakeVisible (s);
        }

        void updateDbLabel()
        {
            const double v = fader.getValue();
            dbLabel.setText (v <= -59.5 ? juce::String ("-inf") : juce::String (v, 1) + " dB", juce::dontSendNotification);
        }

        void showPluginMenu()
        {
            auto types = mixer.engine.knownPlugins.getTypes();
            juce::PopupMenu m;

            if (track.getPlugin() != nullptr)
            {
                m.addItem (1, "Open plugin window");
                m.addItem (2, "Remove plugin");
                m.addSeparator();
            }

            if (track.type == Track::Type::instrument)
            {
                m.addSectionHeader ("VST3 instruments");
                for (int i = 0; i < types.size(); ++i)
                    if (types.getReference (i).isInstrument)
                        m.addItem (1000 + i, types.getReference (i).name + "  -  " + types.getReference (i).manufacturerName);

                m.addSectionHeader ("VST3 effects (insert after synth)");
            }
            else
            {
                m.addSectionHeader ("VST3 effects");
            }

            for (int i = 0; i < types.size(); ++i)
                if (! types.getReference (i).isInstrument)
                    m.addItem (1000 + i, types.getReference (i).name + "  -  " + types.getReference (i).manufacturerName);

            m.addSeparator();
            m.addItem (3, "Scan / manage plugins...");

            juce::Component::SafePointer<Strip> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fxButton),
                             [safe, types] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;

                auto& s = *safe;
                auto& engine = s.mixer.engine;

                if (result == 1)
                {
                    PluginWindowManager::get().open (s.track);
                }
                else if (result == 2)
                {
                    PluginWindowManager::get().close (&s.track);
                    engine.removePlugin (s.track);
                }
                else if (result == 3)
                {
                    if (s.mixer.onOpenPluginManager)
                        s.mixer.onOpenPluginManager();
                }
                else if (result >= 1000 && result - 1000 < types.size())
                {
                    PluginWindowManager::get().close (&s.track);
                    const auto err = engine.loadPlugin (s.track, types.getReference (result - 1000));

                    if (err.isNotEmpty())
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                "Could not load plugin", err);
                    else
                        PluginWindowManager::get().open (s.track);
                }
            });
        }

        void timerCallback() override
        {
            muteButton.setToggleState (track.mute.load(), juce::dontSendNotification);
            soloButton.setToggleState (track.solo.load(), juce::dontSendNotification);
            armButton.setToggleState (track.armed.load(), juce::dontSendNotification);

            if (nameLabel.getText() != track.name)
                nameLabel.setText (track.name, juce::dontSendNotification);

            const juce::String fxText = track.getPlugin() != nullptr
                                            ? track.getPlugin()->getName()
                                            : (track.type == Track::Type::instrument ? "Built-in synth" : "No plugin");

            if (fxButton.getButtonText() != fxText)
                fxButton.setButtonText (fxText);

            if (! fader.isMouseButtonDown() && std::abs ((float) fader.getValue() - track.volumeDb.load()) > 0.05f)
            {
                fader.setValue (track.volumeDb.load(), juce::dontSendNotification);
                updateDbLabel();
            }
        }

        MixerView& mixer;
        Track& track;

        juce::Label nameLabel, dbLabel;
        juce::TextButton fxButton { "..." };
        juce::ComboBox waveBox;
        juce::Slider eqLow, eqMid, eqHigh, pan, fader;
        juce::TextButton muteButton { "M" }, soloButton { "S" }, armButton { "R" };
        Meter meter;

        juce::Rectangle<int> knobRow;
        int knobW = 28;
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
            dbLabel.setFont (uiFont (11.0f));
            dbLabel.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (dbLabel);
            updateLabel();

            addAndMakeVisible (meter);
            startTimerHz (8);
        }

        ~MasterStrip() override { stopTimer(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (colours::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (colours::accent2);
            g.fillRoundedRectangle (r.withHeight (4.0f), 2.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (7, 8);
            r.removeFromTop (2);
            title.setBounds (r.removeFromTop (20));
            r.removeFromTop (6);
            dbLabel.setBounds (r.removeFromBottom (16));
            r.removeFromBottom (4);
            meter.setBounds (r.removeFromRight (20).reduced (4, 0));
            fader.setBounds (r);
        }

    private:
        void updateLabel()
        {
            const double v = fader.getValue();
            dbLabel.setText (v <= -59.5 ? juce::String ("-inf") : juce::String (v, 1) + " dB", juce::dontSendNotification);
        }

        void timerCallback() override
        {
            if (! fader.isMouseButtonDown() && std::abs ((float) fader.getValue() - engine.masterDb.load()) > 0.05f)
            {
                fader.setValue (engine.masterDb.load(), juce::dontSendNotification);
                updateLabel();
            }
        }

        AudioEngine& engine;
        juce::Label title, dbLabel;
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
