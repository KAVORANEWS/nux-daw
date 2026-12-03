#include "PianoRoll.h"

namespace nux
{
    static bool isBlackKey (int note)
    {
        const int n = note % 12;
        return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
    }

    //==============================================================================================
    //  Keys: the vertical piano keyboard column on the left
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

            g.setFont (uiFont (9.5f, true));

            for (int note = firstNote; note <= lastNote; ++note)
            {
                const int y = (127 - note) * rowHeight - scrollY;
                const bool black = isBlackKey (note);
                const bool inScale = isNoteInScale (note, owner.scaleRoot, owner.scaleId);

                auto keyCol = black ? juce::Colour (0xff20242e) : juce::Colour (0xffd8dde7);
                if (owner.scaleId > 0 && inScale && ! black)
                    keyCol = keyCol.interpolatedWith (colours::accent2, 0.16f);

                g.setColour (keyCol);
                g.fillRect (0, y, getWidth() - 1, rowHeight - 1);

                if (note % 12 == 0 || (owner.scaleId > 0 && (note % 12) == owner.scaleRoot))
                {
                    g.setColour (black ? colours::accent2 : juce::Colours::black.withAlpha (0.78f));
                    g.drawText (juce::MidiMessage::getMidiNoteName (note, true, true, 3),
                                4, y, getWidth() - 8, rowHeight, juce::Justification::centredRight);
                }
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            heldNote = juce::jlimit (0, 127, 127 - (e.y + scrollY) / rowHeight);
            owner.engine.keyboardState.noteOn (1, heldNote, 0.82f);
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
    //  VelocityLane: bottom lane showing interactive note velocity stalks
    //==============================================================================================
    class PianoRoll::VelocityLane : public juce::Component
    {
    public:
        explicit VelocityLane (PianoRoll& o) : owner (o) {}

        int scrollX = 0;
        bool pushedUndo = false;

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel.darker (0.2f));
            g.setColour (colours::outline);
            g.drawHorizontalLine (0, 0.0f, (float) getWidth());

            g.setColour (colours::textDim);
            g.setFont (uiFont (9.5f, true));
            g.drawText ("VEL", 6, 4, keysWidth - 10, 14, juce::Justification::centredLeft);
            g.drawVerticalLine (keysWidth - 1, 0.0f, (float) getHeight());

            auto* curClip = owner.clip.get();
            if (curClip == nullptr)
                return;

            auto laneArea = getLocalBounds().withTrimmedLeft (keysWidth);
            g.saveState();
            g.reduceClipRegion (laneArea);

            // Reference 50% & 80% guide lines
            g.setColour (colours::outline.withAlpha (0.45f));
            g.drawHorizontalLine (getHeight() - (int) ((float) (getHeight() - 8) * 0.5f), (float) keysWidth, (float) getWidth());

            const float maxBarH = (float) (getHeight() - 10);

            for (size_t i = 0; i < curClip->notes.size(); ++i)
            {
                const auto& n = curClip->notes[i];
                const int nx = keysWidth + (int) std::round (n.startBeat * owner.pixelsPerBeat) - scrollX;
                if (nx < keysWidth - 10 || nx > getWidth() + 10)
                    continue;

                const float bh = juce::jmax (3.0f, maxBarH * juce::jlimit (0.05f, 1.0f, n.velocity));
                const float by = (float) getHeight() - 3.0f - bh;

                const auto col = curClip->colour.withMultipliedBrightness (0.65f + 0.55f * n.velocity);
                g.setColour (col);
                g.fillRoundedRectangle ((float) nx, by, 5.0f, bh, 2.0f);
                g.fillEllipse ((float) nx - 1.0f, by - 2.0f, 7.0f, 7.0f);
            }

            g.restoreState();
        }

        void editAt (juce::Point<int> pos)
        {
            auto* curClip = owner.clip.get();
            if (curClip == nullptr || pos.x < keysWidth)
                return;

            const double targetBeat = (double) (pos.x - keysWidth + scrollX) / owner.pixelsPerBeat;
            const float newVel = juce::jlimit (0.05f, 1.0f,
                                               1.0f - (float) (pos.y - 6) / (float) juce::jmax (1, getHeight() - 10));

            int bestIdx = -1;
            double bestDist = 0.35;
            for (int i = 0; i < (int) curClip->notes.size(); ++i)
            {
                const double d = std::abs (curClip->notes[(size_t) i].startBeat - targetBeat);
                if (d < bestDist)
                {
                    bestDist = d;
                    bestIdx = i;
                }
            }

            if (bestIdx >= 0)
            {
                if (! pushedUndo)
                {
                    owner.engine.pushUndoState ("Edit Note Velocity");
                    pushedUndo = true;
                }
                const juce::ScopedLock sl (owner.engine.lock);
                curClip->notes[(size_t) bestIdx].velocity = newVel;
                repaint();
                owner.repaint();
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            pushedUndo = false;
            editAt (e.getPosition());
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            editAt (e.getPosition());
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (pushedUndo)
                owner.engine.sendChangeMessage();
            pushedUndo = false;
        }

    private:
        PianoRoll& owner;
    };

    //==============================================================================================
    //  Grid: note canvas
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
            auto* curClip = owner.clip.get();
            const int bpb = juce::jmax (1, owner.engine.beatsPerBar.load());

            const int firstNote = juce::jlimit (0, 127, 127 - clipB.getBottom() / rowHeight);
            const int lastNote  = juce::jlimit (0, 127, 127 - clipB.getY() / rowHeight);

            for (int note = firstNote; note <= lastNote; ++note)
            {
                const bool black = isBlackKey (note);
                const bool inScale = isNoteInScale (note, owner.scaleRoot, owner.scaleId);

                auto rowBg = black ? colours::background.darker (0.22f) : colours::panel.darker (0.08f);
                if (owner.scaleId > 0)
                {
                    if ((note % 12) == owner.scaleRoot)
                        rowBg = rowBg.interpolatedWith (colours::accent, 0.14f);
                    else if (inScale)
                        rowBg = rowBg.interpolatedWith (colours::accent2, 0.06f);
                    else
                        rowBg = colours::background.darker (0.35f);
                }

                g.setColour (rowBg);
                g.fillRect (clipB.getX(), (127 - note) * rowHeight, clipB.getWidth(), rowHeight);
                g.setColour (note % 12 == 0 ? juce::Colour (0x28ffffff) : juce::Colour (0x0cffffff));
                g.drawHorizontalLine ((127 - note) * rowHeight + rowHeight - 1,
                                      (float) clipB.getX(), (float) clipB.getRight());
            }

            if (curClip == nullptr)
                return;

            // Beat lines
            const double sub = owner.getSnapBeats();
            const int firstBeat = juce::jmax (0, (int) std::floor (xToBeat (clipB.getX())));
            const int lastBeat  = (int) std::ceil (xToBeat (clipB.getRight()));

            for (int b = firstBeat; b <= lastBeat; ++b)
            {
                g.setColour (b % bpb == 0 ? juce::Colour (0x42ffffff) : juce::Colour (0x1cffffff));
                g.drawVerticalLine (beatToX (b), (float) clipB.getY(), (float) clipB.getBottom());

                if (owner.pixelsPerBeat * sub >= 10.0)
                {
                    g.setColour (juce::Colour (0x0cffffff));
                    for (double s = sub; s < 1.0 - 1.0e-5; s += sub)
                        g.drawVerticalLine (beatToX ((double) b + s), (float) clipB.getY(), (float) clipB.getBottom());
                }
            }

            // Shaded region after clip end
            const int endX = beatToX (curClip->midiLengthBeats);
            g.setColour (juce::Colour (0x66000000));
            g.fillRect (endX, clipB.getY(), getWidth() - endX, clipB.getHeight());
            g.setColour (colours::accent);
            g.drawVerticalLine (endX, (float) clipB.getY(), (float) clipB.getBottom());

            // Notes
            for (size_t i = 0; i < curClip->notes.size(); ++i)
            {
                const auto& n = curClip->notes[i];
                const auto r = noteRect (n);
                if (! r.intersects (clipB))
                    continue;

                const auto c = curClip->colour.withMultipliedBrightness (0.68f + 0.52f * n.velocity);
                g.setColour (c);
                g.fillRoundedRectangle (r.toFloat().reduced (0.5f), 2.5f);
                g.setColour (juce::Colours::white.withAlpha ((int) i == selected ? 0.96f : 0.35f));
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 2.5f, (int) i == selected ? 1.4f : 1.0f);
            }

            // Playhead
            const double rel = owner.engine.getPositionBeats() - curClip->startBeat;
            if (rel >= 0.0 && rel <= curClip->midiLengthBeats)
            {
                g.setColour (juce::Colours::white.withAlpha (0.88f));
                g.fillRect (beatToX (rel), clipB.getY(), 2, clipB.getHeight());
            }
        }

        //------------------------------------------------------------------------------------------
        enum class Mode { none, move, resize, velocity };
        Mode   mode = Mode::none;
        int    selected = -1;
        double grabOffset = 0.0;
        float  startVelocity = 0.8f;
        int    auditioned = -1;
        bool   pushedUndo = false;

        void audition (int note)
        {
            stopAudition();
            auditioned = note;
            owner.engine.keyboardState.noteOn (1, note, 0.82f);
        }

        void stopAudition()
        {
            if (auditioned >= 0)
                owner.engine.keyboardState.noteOff (1, auditioned, 0.0f);
            auditioned = -1;
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* curClip = owner.clip.get();
            if (curClip == nullptr)
                return;

            pushedUndo = false;
            auto& eng = owner.engine;
            const int idx = noteAt (e.getPosition());

            if (e.mods.isPopupMenu())
            {
                if (idx >= 0)
                {
                    eng.pushUndoState ("Delete Note");
                    {
                        const juce::ScopedLock sl (eng.lock);
                        curClip->notes.erase (curClip->notes.begin() + idx);
                    }
                    selected = -1;
                    repaint();
                    owner.velocityLane->repaint();
                    eng.sendChangeMessage();
                }
                return;
            }

            if (idx >= 0)
            {
                selected = idx;
                auto& n = curClip->notes[(size_t) idx];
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
                if (beat < 0.0 || beat >= curClip->midiLengthBeats)
                    return;

                eng.pushUndoState ("Add Note");
                pushedUndo = true;

                MidiNote n;
                n.note = juce::jlimit (0, 127, 127 - e.y / rowHeight);
                n.startBeat = beat;
                n.lengthBeats = juce::jmin (owner.lastNoteLength, curClip->midiLengthBeats - beat);
                n.velocity = 0.80f;

                {
                    const juce::ScopedLock sl (eng.lock);
                    curClip->notes.push_back (n);
                }

                selected = (int) curClip->notes.size() - 1;
                grabOffset = 0.0;
                mode = Mode::move;
                audition (n.note);
            }

            repaint();
            owner.velocityLane->repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto* curClip = owner.clip.get();
            if (curClip == nullptr || selected < 0 || selected >= (int) curClip->notes.size() || mode == Mode::none)
                return;

            if (! pushedUndo)
            {
                owner.engine.pushUndoState ("Edit Note");
                pushedUndo = true;
            }

            auto& n = curClip->notes[(size_t) selected];
            const juce::ScopedLock sl (owner.engine.lock);

            if (mode == Mode::move)
            {
                n.startBeat = juce::jlimit (0.0, juce::jmax (0.0, curClip->midiLengthBeats - owner.getSnapBeats()),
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
                n.lengthBeats = juce::jlimit (owner.getSnapBeats(), curClip->midiLengthBeats - n.startBeat,
                                              juce::jmax (owner.getSnapBeats(), len));
            }
            else if (mode == Mode::velocity)
            {
                n.velocity = juce::jlimit (0.05f, 1.0f, startVelocity + (float) (e.getMouseDownY() - e.y) / 120.0f);
            }

            repaint();
            owner.velocityLane->repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            stopAudition();

            auto* curClip = owner.clip.get();
            if (curClip != nullptr && selected >= 0 && selected < (int) curClip->notes.size() && mode != Mode::none)
            {
                if (mode != Mode::velocity)
                    owner.lastNoteLength = curClip->notes[(size_t) selected].lengthBeats;

                owner.engine.sendChangeMessage();
            }

            mode = Mode::none;
            pushedUndo = false;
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
        grid         = std::make_unique<Grid> (*this);
        keys         = std::make_unique<Keys> (*this);
        velocityLane = std::make_unique<VelocityLane> (*this);

        viewport.setViewedComponent (grid.get(), false);
        viewport.setScrollBarsShown (true, true);
        viewport.setScrollBarThickness (12);
        viewport.setWantsKeyboardFocus (false);
        viewport.onVisibleAreaChanged = [this] (juce::Rectangle<int> a)
        {
            keys->scrollY = a.getY();
            keys->repaint();
            velocityLane->scrollX = a.getX();
            velocityLane->repaint();
        };

        addAndMakeVisible (viewport);
        addAndMakeVisible (*keys);
        addAndMakeVisible (*velocityLane);

        infoLabel.setFont (uiFont (13.0f, true));
        infoLabel.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (infoLabel);

        snapCaption.setText ("Grid", juce::dontSendNotification);
        snapCaption.setFont (uiFont (10.5f, true));
        snapCaption.setColour (juce::Label::textColourId, colours::textDim);
        snapCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (snapCaption);

        snapBox.addItemList ({ "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 1);
        snapBox.setSelectedId (snapId, juce::dontSendNotification);
        snapBox.setWantsKeyboardFocus (false);
        snapBox.onChange = [this] { snapId = snapBox.getSelectedId(); grid->repaint(); };
        addAndMakeVisible (snapBox);

        scaleCaption.setText ("Scale", juce::dontSendNotification);
        scaleCaption.setFont (uiFont (10.5f, true));
        scaleCaption.setColour (juce::Label::textColourId, colours::textDim);
        scaleCaption.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (scaleCaption);

        for (int r = 0; r < 12; ++r)
            rootBox.addItem (pitchClassName (r), r + 1);
        rootBox.setSelectedId (scaleRoot + 1, juce::dontSendNotification);
        rootBox.setWantsKeyboardFocus (false);
        rootBox.onChange = [this] { scaleRoot = rootBox.getSelectedId() - 1; grid->repaint(); keys->repaint(); };
        addAndMakeVisible (rootBox);

        scaleBox.addItemList ({ "Chromatic", "Major", "Minor", "Min Pent", "Maj Pent", "Dorian", "Harm Min", "Blues" }, 1);
        scaleBox.setSelectedId (1, juce::dontSendNotification);
        scaleBox.setWantsKeyboardFocus (false);
        scaleBox.onChange = [this] { scaleId = scaleBox.getSelectedId() - 1; grid->repaint(); keys->repaint(); };
        addAndMakeVisible (scaleBox);

        for (auto* b : { &quantizeButton, &downSemiBtn, &upSemiBtn, &downOctBtn, &upOctBtn,
                         &zoomInButton, &zoomOutButton, &clearButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        quantizeButton.onClick = [this] { quantizeNotes(); };
        downSemiBtn.onClick    = [this] { transposeNotes (-1); };
        upSemiBtn.onClick      = [this] { transposeNotes (+1); };
        downOctBtn.onClick     = [this] { transposeNotes (-12); };
        upOctBtn.onClick       = [this] { transposeNotes (+12); };
        zoomInButton.onClick   = [this] { zoomBy (1.25); };
        zoomOutButton.onClick  = [this] { zoomBy (0.8); };

        clearButton.onClick = [this]
        {
            if (clip == nullptr)
                return;

            engine.pushUndoState ("Clear MIDI Notes");
            {
                const juce::ScopedLock sl (engine.lock);
                clip->notes.clear();
                for (auto& t : engine.tracks)
                    t->requestAllNotesOff();
            }

            grid->selected = -1;
            grid->repaint();
            velocityLane->repaint();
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
            case 5:  return 1.0 / 3.0; // 1/8 triplet
            case 6:  return 1.0 / 6.0; // 1/16 triplet
            default: return 0.25;
        }
    }

    void PianoRoll::quantizeNotes()
    {
        if (clip == nullptr || clip->notes.empty())
            return;

        engine.pushUndoState ("Quantize Notes");
        const double s = getSnapBeats();
        {
            const juce::ScopedLock sl (engine.lock);
            for (auto& n : clip->notes)
            {
                n.startBeat = juce::jlimit (0.0, juce::jmax (0.0, clip->midiLengthBeats - s),
                                            std::round (n.startBeat / s) * s);
                n.lengthBeats = juce::jmax (s, std::round (n.lengthBeats / s) * s);
            }
        }
        grid->repaint();
        velocityLane->repaint();
        engine.sendChangeMessage();
    }

    void PianoRoll::transposeNotes (int semitones)
    {
        if (clip == nullptr || clip->notes.empty() || semitones == 0)
            return;

        engine.pushUndoState ("Transpose Notes");
        {
            const juce::ScopedLock sl (engine.lock);
            for (auto& n : clip->notes)
                n.note = juce::jlimit (0, 127, n.note + semitones);
            for (auto& t : engine.tracks)
                t->requestAllNotesOff();
        }
        grid->repaint();
        engine.sendChangeMessage();
    }

    void PianoRoll::setClip (std::shared_ptr<Clip> newClip)
    {
        if (newClip != nullptr && newClip->type != Clip::Type::midi)
            newClip = nullptr;

        const bool changed = clip != newClip;
        clip = std::move (newClip);
        grid->selected = -1;

        const bool has = clip != nullptr;
        for (auto* c : getChildren())
            if (c != &infoLabel)
                c->setVisible (has);

        updateInfo();
        updateGridSize();

        if (has && changed)
        {
            int centerNote = 72;
            if (! clip->notes.empty())
            {
                int sum = 0;
                for (const auto& n : clip->notes) sum += n.note;
                centerNote = juce::jlimit (24, 108, sum / (int) clip->notes.size());
            }
            viewport.setViewPosition (0, juce::jmax (0, (127 - centerNote - 6) * rowHeight));
        }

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
        velocityLane->repaint();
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
            g.setFont (uiFont (14.5f));
            g.drawText ("Select or double-click a MIDI clip on the Arrangement timeline to edit its notes & velocities.\n"
                        "Left-click = Add / Move Note   •   Right-click = Delete   •   Drag Bottom VEL Lane = Sculpt Velocities   •   Q = Quantize",
                        getLocalBounds().withTrimmedTop (toolbarHeight), juce::Justification::centred);
        }
    }

    void PianoRoll::resized()
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (toolbarHeight).reduced (8, 4);

        clearButton.setBounds    (bar.removeFromRight (50)); bar.removeFromRight (6);
        zoomInButton.setBounds   (bar.removeFromRight (24)); bar.removeFromRight (2);
        zoomOutButton.setBounds  (bar.removeFromRight (24)); bar.removeFromRight (8);
        upOctBtn.setBounds       (bar.removeFromRight (36)); bar.removeFromRight (2);
        downOctBtn.setBounds     (bar.removeFromRight (36)); bar.removeFromRight (2);
        upSemiBtn.setBounds      (bar.removeFromRight (30)); bar.removeFromRight (2);
        downSemiBtn.setBounds    (bar.removeFromRight (30)); bar.removeFromRight (6);
        quantizeButton.setBounds (bar.removeFromRight (68)); bar.removeFromRight (8);
        scaleBox.setBounds       (bar.removeFromRight (98)); bar.removeFromRight (2);
        rootBox.setBounds        (bar.removeFromRight (52)); bar.removeFromRight (2);
        scaleCaption.setBounds   (bar.removeFromRight (38)); bar.removeFromRight (6);
        snapBox.setBounds        (bar.removeFromRight (72)); bar.removeFromRight (2);
        snapCaption.setBounds    (bar.removeFromRight (32));
        infoLabel.setBounds      (bar);

        velocityLane->setBounds (r.removeFromBottom (velocityHeight));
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
        velocityLane->repaint();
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
