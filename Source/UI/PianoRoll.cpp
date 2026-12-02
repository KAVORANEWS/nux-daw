#include "PianoRoll.h"

namespace nux
{
    static bool isBlackKey (int note)
    {
        const int n = note % 12;
        return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
    }

    //==============================================================================================
    //  Keys: the piano column on the left
    //==============================================================================================
    class PianoRoll::Keys : public juce::Component
    {
    public:
        explicit Keys (PianoRoll& o) : owner (o) {}

        int scrollY = 0;

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);

            const int firstNote = juce::jlimit (0, 127, 127 - (scrollY + getHeight()) / rowHeight);
            const int lastNote  = juce::jlimit (0, 127, 127 - scrollY / rowHeight);

            g.setFont (uiFont (10.0f, true));

            for (int note = firstNote; note <= lastNote; ++note)
            {
                const int y = (127 - note) * rowHeight - scrollY;
                const bool black = isBlackKey (note);

                g.setColour (black ? juce::Colour (0xff22262e) : juce::Colour (0xffd8dce4));
                g.fillRect (0, y, getWidth() - 1, rowHeight - 1);

                if (note % 12 == 0)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.7f));
                    g.drawText (juce::MidiMessage::getMidiNoteName (note, true, true, 3),
                                4, y, getWidth() - 8, rowHeight, juce::Justification::centredRight);
                }
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            heldNote = juce::jlimit (0, 127, 127 - (e.y + scrollY) / rowHeight);
            owner.engine.keyboardState.noteOn (1, heldNote, 0.8f);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (heldNote >= 0)
                owner.engine.keyboardState.noteOff (1, heldNote, 0.0f);

            heldNote = -1;
        }

    private:
        PianoRoll& owner;
        int heldNote = -1;
    };

    //==============================================================================================
    //  Grid: notes
    //==============================================================================================
    class PianoRoll::Grid : public juce::Component
    {
    public:
        explicit Grid (PianoRoll& o) : owner (o) {}

        double xToBeat (int x) const { return (double) x / owner.pixelsPerBeat; }
        int beatToX (double b) const { return (int) std::round (b * owner.pixelsPerBeat); }
        double snap (double b) const
        {
            const double s = owner.getSnapBeats();
            return std::round (b / s) * s;
        }

        juce::Rectangle<int> noteRect (const MidiNote& n) const
        {
            return { beatToX (n.startBeat), (127 - n.note) * rowHeight,
                     juce::jmax (4, beatToX (n.lengthBeats)), rowHeight };
        }

        int noteAt (juce::Point<int> p) const
        {
            if (owner.clip == nullptr)
                return -1;

            for (int i = (int) owner.clip->notes.size() - 1; i >= 0; --i)
                if (noteRect (owner.clip->notes[(size_t) i]).contains (p))
                    return i;

            return -1;
        }

        void paint (juce::Graphics& g) override
        {
            const auto clipB = g.getClipBounds();
            auto* clip = owner.clip.get();
            const int bpb = owner.engine.beatsPerBar.load();

            const int firstNote = juce::jlimit (0, 127, 127 - clipB.getBottom() / rowHeight);
            const int lastNote  = juce::jlimit (0, 127, 127 - clipB.getY() / rowHeight);

            for (int note = firstNote; note <= lastNote; ++note)
            {
                g.setColour (isBlackKey (note) ? colours::background.darker (0.2f) : colours::panel.darker (0.1f));
                g.fillRect (clipB.getX(), (127 - note) * rowHeight, clipB.getWidth(), rowHeight);
                g.setColour (note % 12 == 0 ? juce::Colour (0x28ffffff) : juce::Colour (0x0cffffff));
                g.drawHorizontalLine ((127 - note) * rowHeight + rowHeight - 1, (float) clipB.getX(), (float) clipB.getRight());
            }

            if (clip == nullptr)
                return;

            // beat lines
            const double sub = owner.getSnapBeats();
            const int firstBeat = juce::jmax (0, (int) std::floor (xToBeat (clipB.getX())));
            const int lastBeat = (int) std::ceil (xToBeat (clipB.getRight()));

            for (int b = firstBeat; b <= lastBeat; ++b)
            {
                g.setColour (b % bpb == 0 ? juce::Colour (0x40ffffff) : juce::Colour (0x1cffffff));
                g.drawVerticalLine (beatToX (b), (float) clipB.getY(), (float) clipB.getBottom());

                if (owner.pixelsPerBeat * sub >= 10.0)
                {
                    g.setColour (juce::Colour (0x0affffff));
                    for (double s = sub; s < 1.0 - 1.0e-6; s += sub)
                        g.drawVerticalLine (beatToX ((double) b + s), (float) clipB.getY(), (float) clipB.getBottom());
                }
            }

            // area after the end of the clip
            const int endX = beatToX (clip->midiLengthBeats);
            g.setColour (juce::Colour (0x66000000));
            g.fillRect (endX, clipB.getY(), getWidth() - endX, clipB.getHeight());
            g.setColour (colours::accent);
            g.drawVerticalLine (endX, (float) clipB.getY(), (float) clipB.getBottom());

            // notes
            for (size_t i = 0; i < clip->notes.size(); ++i)
            {
                const auto& n = clip->notes[i];
                const auto r = noteRect (n);
                if (! r.intersects (clipB))
                    continue;

                const auto c = clip->colour.withMultipliedBrightness (0.7f + 0.5f * n.velocity);
                g.setColour (c);
                g.fillRoundedRectangle (r.toFloat().reduced (0.5f), 2.0f);
                g.setColour (juce::Colours::white.withAlpha ((int) i == selected ? 0.95f : 0.35f));
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 2.0f, 1.0f);
            }

            // playhead
            const double rel = owner.engine.getPositionBeats() - clip->startBeat;
            if (rel >= 0.0 && rel <= clip->midiLengthBeats)
            {
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.fillRect (beatToX (rel), clipB.getY(), 2, clipB.getHeight());
            }
        }

        //------------------------------------------------------------------------------------------
        enum class Mode { none, move, resize, velocity };
        Mode mode = Mode::none;
        int selected = -1;
        double grabOffset = 0.0;
        float startVelocity = 0.8f;
        int auditioned = -1;

        void audition (int note)
        {
            stopAudition();
            auditioned = note;
            owner.engine.keyboardState.noteOn (1, note, 0.8f);
        }

        void stopAudition()
        {
            if (auditioned >= 0)
                owner.engine.keyboardState.noteOff (1, auditioned, 0.0f);

            auditioned = -1;
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* clip = owner.clip.get();
            if (clip == nullptr)
                return;

            auto& engine = owner.engine;
            const int idx = noteAt (e.getPosition());

            if (e.mods.isPopupMenu())
            {
                if (idx >= 0)
                {
                    {
                        const juce::ScopedLock sl (engine.lock);
                        clip->notes.erase (clip->notes.begin() + idx);
                    }
                    selected = -1;
                    repaint();
                    engine.sendChangeMessage();
                }
                return;
            }

            if (idx >= 0)
            {
                selected = idx;
                auto& n = clip->notes[(size_t) idx];
                const auto r = noteRect (n);

                grabOffset = xToBeat (e.x) - n.startBeat;
                startVelocity = n.velocity;

                if (e.mods.isShiftDown())
                    mode = Mode::velocity;
                else
                    mode = e.x >= r.getRight() - 6 ? Mode::resize : Mode::move;

                audition (n.note);
            }
            else
            {
                const double beat = snap (xToBeat (e.x));
                if (beat < 0.0 || beat >= clip->midiLengthBeats)
                    return;

                MidiNote n;
                n.note = juce::jlimit (0, 127, 127 - e.y / rowHeight);
                n.startBeat = beat;
                n.lengthBeats = juce::jmin (owner.lastNoteLength, clip->midiLengthBeats - beat);
                n.velocity = 0.8f;

                {
                    const juce::ScopedLock sl (engine.lock);
                    clip->notes.push_back (n);
                }

                selected = (int) clip->notes.size() - 1;
                grabOffset = 0.0;
                mode = Mode::move;
                audition (n.note);
            }

            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto* clip = owner.clip.get();
            if (clip == nullptr || selected < 0 || selected >= (int) clip->notes.size() || mode == Mode::none)
                return;

            auto& n = clip->notes[(size_t) selected];
            const juce::ScopedLock sl (owner.engine.lock);

            if (mode == Mode::move)
            {
                n.startBeat = juce::jlimit (0.0, juce::jmax (0.0, clip->midiLengthBeats - owner.getSnapBeats()),
                                            snap (xToBeat (e.x) - grabOffset));
                const int pitch = juce::jlimit (0, 127, 127 - e.y / rowHeight);

                if (pitch != n.note)
                {
                    n.note = pitch;
                    audition (pitch);
                }
            }
            else if (mode == Mode::resize)
            {
                const double len = snap (xToBeat (e.x) - n.startBeat);
                n.lengthBeats = juce::jlimit (owner.getSnapBeats(), clip->midiLengthBeats - n.startBeat,
                                              juce::jmax (owner.getSnapBeats(), len));
            }
            else if (mode == Mode::velocity)
            {
                n.velocity = juce::jlimit (0.05f, 1.0f, startVelocity + (float) (e.getMouseDownY() - e.y) / 120.0f);
            }

            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            stopAudition();

            auto* clip = owner.clip.get();
            if (clip != nullptr && selected >= 0 && selected < (int) clip->notes.size() && mode != Mode::none)
            {
                if (mode != Mode::velocity)
                    owner.lastNoteLength = clip->notes[(size_t) selected].lengthBeats;

                owner.engine.sendChangeMessage();
            }

            mode = Mode::none;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int idx = noteAt (e.getPosition());
            const bool edge = idx >= 0 && e.x >= noteRect (owner.clip->notes[(size_t) idx]).getRight() - 6;
            setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCtrlDown() || e.mods.isCommandDown())
                owner.zoomBy (w.deltaY > 0.0f ? 1.15 : 1.0 / 1.15);
            else
                juce::Component::mouseWheelMove (e, w);
        }

    private:
        PianoRoll& owner;
    };

    //==============================================================================================
    PianoRoll::PianoRoll (AudioEngine& e) : engine (e)
    {
        grid = std::make_unique<Grid> (*this);
        keys = std::make_unique<Keys> (*this);

        viewport.setViewedComponent (grid.get(), false);
        viewport.setScrollBarsShown (true, true);
        viewport.setScrollBarThickness (12);
        viewport.setWantsKeyboardFocus (false);
        viewport.onVisibleAreaChanged = [this] (juce::Rectangle<int> a)
        {
            keys->scrollY = a.getY();
            keys->repaint();
        };

        addAndMakeVisible (viewport);
        addAndMakeVisible (*keys);

        infoLabel.setFont (uiFont (13.0f, true));
        infoLabel.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (infoLabel);

        snapCaption.setText ("Grid", juce::dontSendNotification);
        snapCaption.setColour (juce::Label::textColourId, colours::textDim);
        snapCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (snapCaption);

        snapBox.addItemList ({ "1/4", "1/8", "1/16", "1/32" }, 1);
        snapBox.setSelectedId (snapId, juce::dontSendNotification);
        snapBox.setWantsKeyboardFocus (false);
        snapBox.onChange = [this] { snapId = snapBox.getSelectedId(); grid->repaint(); };
        addAndMakeVisible (snapBox);

        for (auto* b : { &zoomInButton, &zoomOutButton, &clearButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        zoomInButton.onClick  = [this] { zoomBy (1.25); };
        zoomOutButton.onClick = [this] { zoomBy (0.8); };
        clearButton.onClick   = [this]
        {
            if (clip == nullptr)
                return;

            {
                const juce::ScopedLock sl (engine.lock);
                clip->notes.clear();
                for (auto& t : engine.tracks)
                    t->requestAllNotesOff();
            }

            grid->selected = -1;
            grid->repaint();
            engine.sendChangeMessage();
        };

        engine.addChangeListener (this);
        setClip (nullptr);
        startTimerHz (30);
    }

    PianoRoll::~PianoRoll()
    {
        stopTimer();
        engine.removeChangeListener (this);
        viewport.setViewedComponent (nullptr, false);
    }

    double PianoRoll::getSnapBeats() const
    {
        switch (snapId)
        {
            case 1:  return 1.0;
            case 2:  return 0.5;
            case 4:  return 0.125;
            default: return 0.25;
        }
    }

    void PianoRoll::setClip (std::shared_ptr<Clip> newClip)
    {
        if (newClip != nullptr && newClip->type != Clip::Type::midi)
            newClip = nullptr;

        const bool changed = clip != newClip;
        clip = std::move (newClip);
        grid->selected = -1;

        const bool has = clip != nullptr;
        viewport.setVisible (has);
        keys->setVisible (has);
        snapBox.setVisible (has);
        snapCaption.setVisible (has);
        zoomInButton.setVisible (has);
        zoomOutButton.setVisible (has);
        clearButton.setVisible (has);

        updateInfo();
        updateGridSize();

        if (has && changed)
            viewport.setViewPosition (0, juce::jmax (0, (127 - 84) * rowHeight));

        repaint();
    }

    void PianoRoll::updateInfo()
    {
        if (clip == nullptr)
        {
            infoLabel.setText ({}, juce::dontSendNotification);
            return;
        }

        auto* owner = engine.findTrackOwning (clip.get());
        infoLabel.setText ((owner != nullptr ? owner->name + "  >  " : juce::String()) + clip->name
                               + "   (" + juce::String (clip->notes.size()) + " notes)",
                           juce::dontSendNotification);
    }

    void PianoRoll::updateGridSize()
    {
        const double beats = clip != nullptr ? clip->midiLengthBeats + 2.0 : 4.0;
        const int w = juce::jmax (viewport.getMaximumVisibleWidth(), (int) std::round (beats * pixelsPerBeat));
        grid->setSize (w, 128 * rowHeight);
    }

    void PianoRoll::zoomBy (double factor)
    {
        pixelsPerBeat = juce::jlimit (20.0, 400.0, pixelsPerBeat * factor);
        updateGridSize();
        grid->repaint();
    }

    void PianoRoll::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRect (0, 0, getWidth(), toolbarHeight);
        g.setColour (colours::outline);
        g.drawHorizontalLine (toolbarHeight - 1, 0.0f, (float) getWidth());

        if (clip == nullptr)
        {
            g.setColour (colours::textDim);
            g.setFont (uiFont (15.0f));
            g.drawText ("Double-click a MIDI clip on a synth track to edit its notes here.\n"
                        "Click = add note   -   Right-click = delete   -   Shift+drag = velocity   -   Drag right edge = length",
                        getLocalBounds().withTrimmedTop (toolbarHeight), juce::Justification::centred);
        }
    }

    void PianoRoll::resized()
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (toolbarHeight).reduced (8, 3);

        clearButton.setBounds (bar.removeFromRight (56));
        bar.removeFromRight (8);
        zoomInButton.setBounds (bar.removeFromRight (26));
        bar.removeFromRight (2);
        zoomOutButton.setBounds (bar.removeFromRight (26));
        bar.removeFromRight (10);
        snapBox.setBounds (bar.removeFromRight (70));
        snapCaption.setBounds (bar.removeFromRight (40));
        infoLabel.setBounds (bar);

        keys->setBounds (r.removeFromLeft (keysWidth).withTrimmedBottom (12));
        viewport.setBounds (r);
        updateGridSize();
    }

    void PianoRoll::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        if (clip != nullptr && engine.findTrackOwning (clip.get()) == nullptr)
        {
            setClip (nullptr);
            return;
        }

        updateInfo();
        updateGridSize();
        grid->repaint();
    }

    void PianoRoll::timerCallback()
    {
        if (clip == nullptr || ! isShowing())
            return;

        const int x = grid->beatToX (engine.getPositionBeats() - clip->startBeat);

        if (x != lastPlayheadX)
        {
            grid->repaint (lastPlayheadX - 2, 0, 6, grid->getHeight());
            grid->repaint (x - 2, 0, 6, grid->getHeight());
            lastPlayheadX = x;
        }
    }
}
