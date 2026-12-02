#include "TransportBar.h"

namespace nux
{
    TransportBar::TransportBar (AudioEngine& e)
        : engine (e), masterMeter (e.masterPeakL, e.masterPeakR, true)
    {
        for (auto* b : { &rewindButton, &playButton, &stopButton, &recordButton, &loopButton, &clickButton })
            addAndMakeVisible (b);

        playButton.activeColour   = colours::accent2.darker (0.2f);
        recordButton.activeColour = colours::record;
        loopButton.activeColour   = colours::accent;
        clickButton.activeColour  = colours::accent;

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
        clickButton.onClick  = [this] { engine.metronomeOn = ! engine.metronomeOn.load(); };

        auto styleReadout = [] (juce::Label& l, float size)
        {
            l.setFont (juce::Font (juce::FontOptions { "Consolas", size, juce::Font::bold }));
            l.setJustificationType (juce::Justification::centred);
            l.setColour (juce::Label::textColourId, colours::text);
            l.setColour (juce::Label::backgroundColourId, colours::background);
        };

        addAndMakeVisible (barsLabel);
        addAndMakeVisible (timeLabel);
        styleReadout (barsLabel, 22.0f);
        styleReadout (timeLabel, 16.0f);
        timeLabel.setColour (juce::Label::textColourId, colours::textDim);

        tempoCaption.setText ("BPM", juce::dontSendNotification);
        tempoCaption.setColour (juce::Label::textColourId, colours::textDim);
        tempoCaption.setFont (uiFont (11.0f, true));
        tempoCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (tempoCaption);

        tempoSlider.setSliderStyle (juce::Slider::IncDecButtons);
        tempoSlider.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
        tempoSlider.setRange (20.0, 300.0, 0.1);
        tempoSlider.setValue (engine.bpm.load(), juce::dontSendNotification);
        tempoSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 62, 28);
        tempoSlider.setWantsKeyboardFocus (false);
        tempoSlider.onValueChange = [this] { engine.setBpm (tempoSlider.getValue()); };
        addAndMakeVisible (tempoSlider);

        sigLabel.setText ("4/4", juce::dontSendNotification);
        sigLabel.setJustificationType (juce::Justification::centred);
        sigLabel.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (sigLabel);

        masterCaption.setText ("MASTER", juce::dontSendNotification);
        masterCaption.setColour (juce::Label::textColourId, colours::textDim);
        masterCaption.setFont (uiFont (11.0f, true));
        masterCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (masterCaption);

        masterSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        masterSlider.setRange (-60.0, 6.0, 0.1);
        masterSlider.setSkewFactorFromMidPoint (-12.0);
        masterSlider.setDoubleClickReturnValue (true, 0.0);
        masterSlider.setValue (engine.masterDb.load(), juce::dontSendNotification);
        masterSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 22);
        masterSlider.setTextValueSuffix (" dB");
        masterSlider.setWantsKeyboardFocus (false);
        masterSlider.onValueChange = [this] { engine.masterDb = (float) masterSlider.getValue(); };
        addAndMakeVisible (masterSlider);
        addAndMakeVisible (masterMeter);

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

    void TransportBar::paint (juce::Graphics& g)
    {
        g.fillAll (colours::panel);
        g.setColour (colours::outline);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void TransportBar::resized()
    {
        auto area = getLocalBounds().reduced (10, 8);
        const int bw = 40;

        for (auto* b : { &rewindButton, &playButton, &stopButton, &recordButton })
        {
            b->setBounds (area.removeFromLeft (bw));
            area.removeFromLeft (6);
        }

        area.removeFromLeft (8);
        loopButton.setBounds (area.removeFromLeft (52));
        area.removeFromLeft (6);
        clickButton.setBounds (area.removeFromLeft (56));
        area.removeFromLeft (18);

        barsLabel.setBounds (area.removeFromLeft (150));
        area.removeFromLeft (6);
        timeLabel.setBounds (area.removeFromLeft (110));
        area.removeFromLeft (18);

        tempoCaption.setBounds (area.removeFromLeft (34));
        tempoSlider.setBounds (area.removeFromLeft (110));
        sigLabel.setBounds (area.removeFromLeft (40));

        auto right = area.removeFromRight (juce::jmin (380, area.getWidth()));
        masterCaption.setBounds (right.removeFromLeft (54));
        right.removeFromLeft (4);
        auto meterArea = right.removeFromBottom (12).reduced (0, 0);
        masterMeter.setBounds (meterArea.withTrimmedRight (58));
        masterSlider.setBounds (right);
    }

    void TransportBar::timerCallback()
    {
        const double beat = engine.getPositionBeats();
        const int bpb = engine.beatsPerBar.load();
        const int bar = (int) std::floor (beat / bpb) + 1;
        const int beatInBar = (int) std::floor (std::fmod (beat, (double) bpb)) + 1;
        const int ticks = (int) ((beat - std::floor (beat)) * 960.0);

        barsLabel.setText (juce::String::formatted ("%03d : %d : %03d", bar, beatInBar, ticks), juce::dontSendNotification);

        const double secs = engine.getPositionSeconds();
        const int mins = (int) (secs / 60.0);
        timeLabel.setText (juce::String::formatted ("%02d:%06.3f", mins, secs - mins * 60.0), juce::dontSendNotification);

        playButton.setToggleState (engine.isPlaying(), juce::dontSendNotification);
        recordButton.setToggleState (engine.isRecording(), juce::dontSendNotification);
        loopButton.setToggleState (engine.loopEnabled.load(), juce::dontSendNotification);
        clickButton.setToggleState (engine.metronomeOn.load(), juce::dontSendNotification);

        if (! tempoSlider.isMouseButtonDown() && std::abs (tempoSlider.getValue() - engine.bpm.load()) > 0.001)
            tempoSlider.setValue (engine.bpm.load(), juce::dontSendNotification);

        if (! masterSlider.isMouseButtonDown() && std::abs ((float) masterSlider.getValue() - engine.masterDb.load()) > 0.05f)
            masterSlider.setValue (engine.masterDb.load(), juce::dontSendNotification);
    }
}
