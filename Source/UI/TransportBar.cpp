#include "TransportBar.h"

namespace nux
{
    TransportBar::TransportBar (AudioEngine& e)
        : engine (e), masterMeter (e.masterPeakL, e.masterPeakR, true)
    {
        for (auto* b : { &undoButton, &redoButton, &rewindButton, &playButton, &stopButton, &recordButton,
                         &loopButton, &clickButton, &countInButton, &panicButton, &tapButton, &sigButton, &limiterButton })
            addAndMakeVisible (b);

        playButton.activeColour    = colours::accent2.darker (0.18f);
        recordButton.activeColour  = colours::record;
        loopButton.activeColour    = colours::accent;
        clickButton.activeColour   = colours::accent;
        countInButton.activeColour = colours::warn.darker (0.25f);
        limiterButton.activeColour = colours::accent2.darker (0.25f);

        undoButton.onClick = [this]
        {
            if (engine.undo() && onProjectMutated)
                onProjectMutated();
        };
        redoButton.onClick = [this]
        {
            if (engine.redo() && onProjectMutated)
                onProjectMutated();
        };
        rewindButton.onClick = [this] { engine.returnToStart(); };
        playButton.onClick   = [this] { togglePlay(); };
        stopButton.onClick   = [this] { stopOrRewind(); };
        recordButton.onClick = [this] { toggleRecord(); };
        loopButton.onClick   = [this]
        {
            const bool on = ! engine.loopEnabled.load();
            engine.loopEnabled = on;
            if (on && engine.loopEndBeat.load() <= engine.loopStartBeat.load())
                engine.loopEndBeat = engine.loopStartBeat.load() + 4.0 * engine.beatsPerBar.load();
        };
        clickButton.onClick   = [this] { engine.metronomeOn = ! engine.metronomeOn.load(); };
        countInButton.onClick = [this] { engine.countInEnabled = ! engine.countInEnabled.load(); };
        panicButton.onClick   = [this] { engine.panicAllNotesOff(); };
        tapButton.onClick     = [this] { tapTempo(); };
        sigButton.onClick     = [this] { showTimeSigMenu(); };
        limiterButton.onClick = [this] { engine.masterLimiterOn = ! engine.masterLimiterOn.load(); };

        auto styleReadout = [] (juce::Label& l, float size)
        {
            l.setFont (juce::Font (juce::FontOptions { "Consolas", size, juce::Font::bold }));
            l.setJustificationType (juce::Justification::centred);
            l.setColour (juce::Label::textColourId, colours::text);
        };

        addAndMakeVisible (barsLabel);
        addAndMakeVisible (timeLabel);
        styleReadout (barsLabel, 19.0f);
        styleReadout (timeLabel, 14.0f);
        timeLabel.setColour (juce::Label::textColourId, colours::accent2);

        tempoCaption.setText ("BPM", juce::dontSendNotification);
        tempoCaption.setColour (juce::Label::textColourId, colours::textDim);
        tempoCaption.setFont (uiFont (10.5f, true));
        tempoCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (tempoCaption);

        tempoSlider.setSliderStyle (juce::Slider::IncDecButtons);
        tempoSlider.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
        tempoSlider.setRange (20.0, 300.0, 0.1);
        tempoSlider.setValue (engine.bpm.load(), juce::dontSendNotification);
        tempoSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 56, 26);
        tempoSlider.setWantsKeyboardFocus (false);
        tempoSlider.onValueChange = [this] { engine.setBpm (tempoSlider.getValue()); };
        addAndMakeVisible (tempoSlider);

        masterSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        masterSlider.setRange (-60.0, 6.0, 0.1);
        masterSlider.setSkewFactorFromMidPoint (-12.0);
        masterSlider.setDoubleClickReturnValue (true, 0.0);
        masterSlider.setValue (engine.masterDb.load(), juce::dontSendNotification);
        masterSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 20);
        masterSlider.setTextValueSuffix (" dB");
        masterSlider.setWantsKeyboardFocus (false);
        masterSlider.onValueChange = [this] { engine.masterDb = (float) masterSlider.getValue(); };
        addAndMakeVisible (masterSlider);
        addAndMakeVisible (masterMeter);

        cpuLabel.setFont (uiFont (10.5f, true));
        cpuLabel.setJustificationType (juce::Justification::centredRight);
        cpuLabel.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (cpuLabel);

        startTimerHz (30);
    }

    TransportBar::~TransportBar() { stopTimer(); }

    void TransportBar::togglePlay()
    {
        if (engine.isPlaying())
            engine.stopTransport();
        else
            engine.play();
    }

    void TransportBar::toggleRecord()
    {
        if (engine.isRecording())
        {
            engine.stopTransport();
            return;
        }

        juce::String err;
        if (! engine.startRecording (err) && onError)
            onError (err);
    }

    void TransportBar::stopOrRewind()
    {
        if (engine.isPlaying())
            engine.stopTransport();
        else
            engine.returnToStart();
    }

    void TransportBar::tapTempo()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (! tapTimes.empty() && now - tapTimes.back() > 2.2)
            tapTimes.clear();

        tapTimes.push_back (now);
        if (tapTimes.size() > 6)
            tapTimes.erase (tapTimes.begin());

        if (tapTimes.size() >= 2)
        {
            const double avgInterval = (tapTimes.back() - tapTimes.front()) / (double) (tapTimes.size() - 1);
            if (avgInterval > 0.15)
                engine.setBpm (std::round (60.0 / avgInterval * 10.0) / 10.0);
        }
    }

    void TransportBar::showTimeSigMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Time Signature");
        m.addItem (4, "4 / 4   Common Time", true, engine.beatsPerBar.load() == 4);
        m.addItem (3, "3 / 4   Waltz",       true, engine.beatsPerBar.load() == 3);
        m.addItem (6, "6 / 8   Compound",    true, engine.beatsPerBar.load() == 6);
        m.addItem (5, "5 / 4   Odd Meter",   true, engine.beatsPerBar.load() == 5);
        m.addItem (7, "7 / 8   Odd Meter",   true, engine.beatsPerBar.load() == 7);

        juce::Component::SafePointer<TransportBar> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sigButton), [safe] (int res)
        {
            if (safe == nullptr || res <= 0)
                return;

            safe->engine.beatsPerBar = res;
            safe->engine.sendChangeMessage();
        });
    }

    void TransportBar::paint (juce::Graphics& g)
    {
        g.fillAll (colours::panel);

        if (! lcdBounds.isEmpty())
        {
            g.setColour (colours::background);
            g.fillRoundedRectangle (lcdBounds.toFloat(), 6.0f);
            g.setColour (colours::outline);
            g.drawRoundedRectangle (lcdBounds.toFloat().reduced (0.5f), 6.0f, 1.0f);
        }

        g.setColour (colours::outline);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void TransportBar::resized()
    {
        auto area = getLocalBounds().reduced (10, 8);

        undoButton.setBounds (area.removeFromLeft (30));
        area.removeFromLeft (4);
        redoButton.setBounds (area.removeFromLeft (30));
        area.removeFromLeft (10);

        for (auto* b : { &rewindButton, &playButton, &stopButton, &recordButton })
        {
            b->setBounds (area.removeFromLeft (38));
            area.removeFromLeft (5);
        }

        area.removeFromLeft (6);
        loopButton.setBounds (area.removeFromLeft (46));
        area.removeFromLeft (4);
        clickButton.setBounds (area.removeFromLeft (50));
        area.removeFromLeft (4);
        countInButton.setBounds (area.removeFromLeft (48));
        area.removeFromLeft (4);
        panicButton.setBounds (area.removeFromLeft (48));
        area.removeFromLeft (12);

        lcdBounds = area.removeFromLeft (236);
        auto lcd = lcdBounds.reduced (6, 2);
        barsLabel.setBounds (lcd.removeFromLeft (130));
        timeLabel.setBounds (lcd);
        area.removeFromLeft (10);

        tempoCaption.setBounds (area.removeFromLeft (30));
        area.removeFromLeft (3);
        tempoSlider.setBounds (area.removeFromLeft (98));
        area.removeFromLeft (4);
        tapButton.setBounds (area.removeFromLeft (38));
        area.removeFromLeft (4);
        sigButton.setBounds (area.removeFromLeft (40));

        auto right = area.removeFromRight (juce::jmin (320, juce::jmax (160, area.getWidth() - 8)));
        auto topRight = right.removeFromTop (24);
        limiterButton.setBounds (topRight.removeFromLeft (38));
        topRight.removeFromLeft (6);
        masterSlider.setBounds (topRight);

        right.removeFromTop (4);
        cpuLabel.setBounds (right.removeFromRight (118));
        right.removeFromRight (6);
        masterMeter.setBounds (right);
    }

    void TransportBar::timerCallback()
    {
        const double beat = engine.getPositionBeats();
        const int bpb = juce::jmax (1, engine.beatsPerBar.load());
        const int bar = (int) std::floor (beat / bpb) + 1;
        const int beatInBar = (int) std::floor (std::fmod (beat, (double) bpb)) + 1;
        const int ticks = (int) ((beat - std::floor (beat)) * 960.0);

        barsLabel.setText (juce::String::formatted ("%03d : %d : %03d", bar, beatInBar, ticks), juce::dontSendNotification);

        const double secs = engine.getPositionSeconds();
        const int mins = (int) (secs / 60.0);
        timeLabel.setText (juce::String::formatted ("%02d:%06.3f", mins, secs - mins * 60.0), juce::dontSendNotification);

        undoButton.setEnabled (engine.canUndo());
        redoButton.setEnabled (engine.canRedo());

        playButton.setToggleState (engine.isPlaying(), juce::dontSendNotification);
        recordButton.setToggleState (engine.isRecording(), juce::dontSendNotification);
        loopButton.setToggleState (engine.loopEnabled.load(), juce::dontSendNotification);
        clickButton.setToggleState (engine.metronomeOn.load(), juce::dontSendNotification);
        countInButton.setToggleState (engine.countInEnabled.load(), juce::dontSendNotification);
        limiterButton.setToggleState (engine.masterLimiterOn.load(), juce::dontSendNotification);

        const juce::String sigTxt = (bpb == 6 || bpb == 7) ? (juce::String (bpb) + "/8") : (juce::String (bpb) + "/4");
        sigButton.setLabelText (sigTxt);

        const int cpuPct = juce::jlimit (0, 100, (int) std::round (engine.cpuLoad.load() * 100.0f));
        const juce::String srTxt = juce::String (engine.getSampleRate() / 1000.0, 1) + "k  CPU " + juce::String (cpuPct) + "%";
        if (cpuLabel.getText() != srTxt)
            cpuLabel.setText (srTxt, juce::dontSendNotification);

        if (! tempoSlider.isMouseButtonDown() && std::abs (tempoSlider.getValue() - engine.bpm.load()) > 0.001)
            tempoSlider.setValue (engine.bpm.load(), juce::dontSendNotification);

        if (! masterSlider.isMouseButtonDown() && std::abs ((float) masterSlider.getValue() - engine.masterDb.load()) > 0.05f)
            masterSlider.setValue (engine.masterDb.load(), juce::dontSendNotification);
    }
}
