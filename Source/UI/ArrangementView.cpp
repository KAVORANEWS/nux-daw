#include "ArrangementView.h"
#include "Meter.h"

namespace nux
{
    //==============================================================================================
    //  Canvas: the scrolling timeline (lanes, grid, clips, playhead)
    //==============================================================================================
    class ArrangementView::Canvas : public juce::Component,
                                    public juce::FileDragAndDropTarget
    {
    public:
        /** Thin transparent layer that only draws the playhead, so playback repaints stay cheap. */
        struct Overlay : public juce::Component
        {
            explicit Overlay (ArrangementView& v) : view (v) { setInterceptsMouseClicks (false, false); }

            void paint (juce::Graphics& g) override
            {
                const int x = view.beatToX (view.engine.getPositionBeats());
                g.setColour (view.engine.isRecording() ? colours::record : juce::Colours::white.withAlpha (0.9f));
                g.fillRect (x, 0, 2, getHeight());
            }

            ArrangementView& view;
        };

        ArrangementView& view;
        Overlay overlay;

        explicit Canvas (ArrangementView& v) : view (v), overlay (v)
        {
            addAndMakeVisible (overlay);
        }

        void resized() override { overlay.setBounds (getLocalBounds()); }

        //------------------------------------------------------------------------------------------
        struct Hit
        {
            Track* track = nullptr;
            std::shared_ptr<Clip> clip;
            bool rightEdge = false;
        };

        Track* trackAt (int y) const
        {
            const int idx = y / trackHeight;
            if (y < 0 || idx < 0 || idx >= (int) view.engine.tracks.size())
                return nullptr;

            return view.engine.tracks[(size_t) idx].get();
        }

        juce::Rectangle<int> clipRect (const Clip& c, int trackIndex) const
        {
            const int x = view.beatToX (c.startBeat);
            const int w = juce::jmax (6, (int) std::round (c.getLengthBeats (view.engine.bpm.load()) * view.pixelsPerBeat));
            return { x, trackIndex * trackHeight + 3, w, trackHeight - 6 };
        }

        Hit hitTest (juce::Point<int> p) const
        {
            Hit hit;
            hit.track = trackAt (p.y);

            if (hit.track == nullptr)
                return hit;

            const int idx = view.engine.indexOfTrack (hit.track);

            for (auto it = hit.track->clips.rbegin(); it != hit.track->clips.rend(); ++it)
            {
                const auto r = clipRect (**it, idx);
                if (r.contains (p))
                {
                    hit.clip = *it;
                    hit.rightEdge = p.x >= r.getRight() - 7;
                    break;
                }
            }

            return hit;
        }

        //------------------------------------------------------------------------------------------
        void paint (juce::Graphics& g) override
        {
            auto& e = view.engine;
            const auto clipB = g.getClipBounds();
            const double ppb = view.pixelsPerBeat;
            const int bpb = e.beatsPerBar.load();
            const double tempo = e.bpm.load();
            const int numTracks = (int) e.tracks.size();

            g.fillAll (colours::background.darker (0.3f));

            for (int i = 0; i < numTracks; ++i)
            {
                const juce::Rectangle<int> lane (0, i * trackHeight, getWidth(), trackHeight);
                if (! lane.intersects (clipB))
                    continue;

                const bool sel = e.tracks[(size_t) i].get() == view.selTrack;
                g.setColour (sel ? colours::panelLight.withAlpha (0.8f) : (i % 2 == 0 ? colours::panel.darker (0.15f) : colours::panel.darker (0.3f)));
                g.fillRect (lane);
                g.setColour (colours::outline.withAlpha (0.6f));
                g.drawHorizontalLine (lane.getBottom() - 1, (float) clipB.getX(), (float) clipB.getRight());
            }

            // grid
            const int firstBeat = juce::jmax (0, (int) std::floor (view.xToBeat (clipB.getX())));
            const int lastBeat = (int) std::ceil (view.xToBeat (clipB.getRight()));

            for (int b = firstBeat; b <= lastBeat; ++b)
            {
                const int x = view.beatToX (b);
                g.setColour (b % bpb == 0 ? juce::Colour (0x30ffffff) : juce::Colour (0x14ffffff));
                g.drawVerticalLine (x, (float) clipB.getY(), (float) clipB.getBottom());

                if (ppb >= 70.0)
                {
                    g.setColour (juce::Colour (0x0affffff));
                    for (int q = 1; q < 4; ++q)
                        g.drawVerticalLine (view.beatToX ((double) b + q * 0.25), (float) clipB.getY(), (float) clipB.getBottom());
                }
            }

            // loop region
            if (e.loopEnabled.load())
            {
                const int x0 = view.beatToX (e.loopStartBeat.load());
                const int x1 = view.beatToX (e.loopEndBeat.load());
                g.setColour (colours::accent.withAlpha (0.08f));
                g.fillRect (x0, 0, x1 - x0, getHeight());
                g.setColour (colours::accent.withAlpha (0.5f));
                g.drawVerticalLine (x0, 0.0f, (float) getHeight());
                g.drawVerticalLine (x1, 0.0f, (float) getHeight());
            }

            // clips
            for (int i = 0; i < numTracks; ++i)
            {
                for (auto& c : e.tracks[(size_t) i]->clips)
                {
                    const auto r = clipRect (*c, i);
                    if (r.intersects (clipB))
                        drawClip (g, *c, r, clipB, tempo, c == view.selClip);
                }
            }

            if (numTracks == 0)
            {
                g.setColour (colours::textDim);
                g.setFont (uiFont (15.0f));
                g.drawText ("Add a track to get started", getLocalBounds().removeFromTop (160), juce::Justification::centred);
            }
        }

        void drawClip (juce::Graphics& g, const Clip& c, juce::Rectangle<int> r, juce::Rectangle<int> clipB,
                       double tempo, bool selected)
        {
            const auto rf = r.toFloat();
            juce::Path outline;
            outline.addRoundedRectangle (rf, 4.0f);

            g.saveState();
            g.reduceClipRegion (outline);

            g.setColour (c.colour.withAlpha (selected ? 0.55f : 0.30f));
            g.fillRect (r);

            auto body = r;
            auto head = body.removeFromTop (16);
            g.setColour (c.colour.withAlpha (0.92f));
            g.fillRect (head);

            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.setFont (uiFont (11.0f, true));
            g.drawText (c.name, head.reduced (5, 0), juce::Justification::centredLeft, true);

            if (c.type == Clip::Type::audio)
                drawWaveform (g, c, body, clipB, tempo);
            else
                drawNotes (g, c, body);

            g.restoreState();

            g.setColour (selected ? juce::Colours::white : c.colour);
            g.drawRoundedRectangle (rf.reduced (0.5f), 4.0f, selected ? 1.6f : 1.0f);
        }

        void drawWaveform (juce::Graphics& g, const Clip& c, juce::Rectangle<int> body,
                           juce::Rectangle<int> clipB, double tempo)
        {
            if (c.audio == nullptr || c.audio->peakMax.empty())
                return;

            const auto& d = *c.audio;
            const int x0 = juce::jmax (body.getX(), clipB.getX());
            const int x1 = juce::jmin (body.getRight(), clipB.getRight());
            const float midY = (float) body.getCentreY();
            const float halfH = (float) body.getHeight() * 0.5f - 2.0f;
            const double secPerPx = 60.0 / tempo / view.pixelsPerBeat;
            const double peaksPerSec = d.sampleRate / (double) AudioData::samplesPerPeak;
            const int numPeaks = (int) d.peakMax.size();

            g.setColour (c.colour.brighter (0.5f).withAlpha (0.9f));

            for (int x = x0; x < x1; ++x)
            {
                const double t0 = (double) (x - body.getX()) * secPerPx + c.offsetSeconds;
                const int p0 = (int) (t0 * peaksPerSec);
                if (p0 >= numPeaks)
                    break;

                const int p1 = juce::jmin (numPeaks, juce::jmax (p0 + 1, (int) ((t0 + secPerPx) * peaksPerSec)));
                float lo = 0.0f, hi = 0.0f;

                for (int p = juce::jmax (0, p0); p < p1; ++p)
                {
                    lo = juce::jmin (lo, d.peakMin[(size_t) p]);
                    hi = juce::jmax (hi, d.peakMax[(size_t) p]);
                }

                const float top = midY - hi * halfH;
                const float bottom = midY - lo * halfH;
                g.fillRect ((float) x, top, 1.0f, juce::jmax (1.0f, bottom - top));
            }
        }

        void drawNotes (juce::Graphics& g, const Clip& c, juce::Rectangle<int> body)
        {
            if (c.notes.empty())
                return;

            int lo = 127, hi = 0;
            for (auto& n : c.notes)
            {
                lo = juce::jmin (lo, n.note);
                hi = juce::jmax (hi, n.note);
            }

            const int span = juce::jmax (8, hi - lo + 1);
            const float rowH = (float) (body.getHeight() - 4) / (float) span;
            g.setColour (c.colour.brighter (0.6f));

            for (auto& n : c.notes)
            {
                const float x = (float) body.getX() + (float) (n.startBeat * view.pixelsPerBeat);
                const float w = juce::jmax (2.0f, (float) (n.lengthBeats * view.pixelsPerBeat) - 1.0f);
                const float y = (float) body.getY() + 2.0f + (float) (hi - n.note) * rowH;
                g.fillRect (x, y, w, juce::jmax (2.0f, rowH - 0.5f));
            }
        }

        //------------------------------------------------------------------------------------------
        enum class DragMode { none, move, resize };
        DragMode dragMode = DragMode::none;
        std::shared_ptr<Clip> dragClip;
        double grabOffset = 0.0;

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto hit = hitTest (e.getPosition());

            if (hit.clip != nullptr)
            {
                view.select (hit.track, hit.clip);

                if (e.mods.isPopupMenu())
                {
                    showClipMenu (hit.clip);
                    return;
                }

                dragClip = hit.clip;
                dragMode = hit.rightEdge ? DragMode::resize : DragMode::move;
                grabOffset = view.xToBeat (e.x) - hit.clip->startBeat;
            }
            else
            {
                view.select (hit.track, nullptr);
                dragMode = DragMode::none;

                if (e.mods.isPopupMenu() && hit.track != nullptr)
                    showLaneMenu (hit.track, view.snap (view.xToBeat (e.x)));
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragClip == nullptr || dragMode == DragMode::none)
                return;

            auto& engine = view.engine;

            if (dragMode == DragMode::move)
            {
                const double newStart = juce::jmax (0.0, view.snap (view.xToBeat (e.x) - grabOffset));

                Track* owner = engine.findTrackOwning (dragClip.get());
                Track* target = trackAt (juce::jlimit (0, juce::jmax (0, getHeight() - 1),
                                                       juce::jlimit (0, (int) engine.tracks.size() * trackHeight - 1, e.y)));
                if (target == nullptr)
                    target = owner;

                if (owner != nullptr && target != nullptr)
                {
                    engine.moveClip (dragClip, *target, newStart);

                    if (auto* now = engine.findTrackOwning (dragClip.get()))
                        view.select (now, dragClip);
                }
            }
            else
            {
                const double length = view.snap (view.xToBeat (e.x) - dragClip->startBeat);
                engine.setClipLength (dragClip, juce::jmax (view.getSnapBeats(), length));
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            dragMode = DragMode::none;
            dragClip = nullptr;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto hit = hitTest (e.getPosition());
            setMouseCursor (hit.clip != nullptr && hit.rightEdge ? juce::MouseCursor::LeftRightResizeCursor
                                                                  : juce::MouseCursor::NormalCursor);
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto hit = hitTest (e.getPosition());

            if (hit.clip != nullptr)
            {
                if (hit.clip->type == Clip::Type::midi && view.onOpenClip)
                    view.onOpenClip (hit.clip);

                return;
            }

            if (hit.track == nullptr)
                return;

            const int bpb = view.engine.beatsPerBar.load();
            const double start = std::floor (view.xToBeat (e.x) / bpb) * bpb;

            if (hit.track->type == Track::Type::instrument)
            {
                if (auto clip = view.engine.addMidiClip (*hit.track, start, (double) bpb))
                {
                    view.select (hit.track, clip);

                    if (view.onOpenClip)
                        view.onOpenClip (clip);
                }
            }
            else if (view.onRequestImport)
            {
                view.onRequestImport (hit.track, view.snap (view.xToBeat (e.x)));
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCtrlDown() || e.mods.isCommandDown())
                view.setZoom (view.pixelsPerBeat * (w.deltaY > 0.0f ? 1.15 : 1.0 / 1.15),
                              e.x - view.viewport.getViewPositionX());
            else
                juce::Component::mouseWheelMove (e, w);
        }

        //------------------------------------------------------------------------------------------
        void showClipMenu (std::shared_ptr<Clip> clip)
        {
            juce::PopupMenu m;
            if (clip->type == Clip::Type::midi)
                m.addItem (1, "Edit in Piano Roll");
            m.addItem (2, "Split at Playhead  (S)");
            m.addItem (3, "Duplicate  (Ctrl+D)");
            m.addSeparator();
            m.addItem (4, "Delete  (Del)");

            juce::Component::SafePointer<Canvas> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, clip] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;

                auto& v = safe->view;
                if (auto* owner = v.engine.findTrackOwning (clip.get()))
                    v.select (owner, clip);

                switch (result)
                {
                    case 1: if (v.onOpenClip) v.onOpenClip (clip); break;
                    case 2: v.splitSelectedClipAtPlayhead(); break;
                    case 3: v.duplicateSelectedClip(); break;
                    case 4: v.deleteSelectedClip(); break;
                    default: break;
                }
            });
        }

        void showLaneMenu (Track* track, double beat)
        {
            juce::PopupMenu m;
            if (track->type == Track::Type::audio)
                m.addItem (1, "Import audio here...");
            else
                m.addItem (2, "New MIDI clip here");

            juce::Component::SafePointer<Canvas> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, track, beat] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;

                auto& v = safe->view;

                if (result == 1 && v.onRequestImport)
                {
                    v.onRequestImport (track, beat);
                }
                else if (result == 2)
                {
                    const int bpb = v.engine.beatsPerBar.load();
                    if (auto clip = v.engine.addMidiClip (*track, std::floor (beat / bpb) * bpb, (double) bpb))
                        v.select (track, clip);
                }
            });
        }

        //------------------------------------------------------------------------------------------
        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            for (auto& f : files)
                if (view.engine.formatManager.findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr)
                    return true;

            return false;
        }

        void filesDropped (const juce::StringArray& files, int x, int y) override
        {
            view.importFiles (files, trackAt (y), view.snap (view.xToBeat (x)));
        }
    };

    //==============================================================================================
    //  Ruler
    //==============================================================================================
    class ArrangementView::Ruler : public juce::Component
    {
    public:
        explicit Ruler (ArrangementView& v) : view (v) {}

        int viewX = 0;

        void paint (juce::Graphics& g) override
        {
            auto& e = view.engine;
            g.fillAll (colours::panel);

            const int bpb = e.beatsPerBar.load();
            const int firstBeat = juce::jmax (0, (int) std::floor (view.xToBeat (viewX)));
            const int lastBeat = (int) std::ceil (view.xToBeat (viewX + getWidth()));

            const int lx0 = view.beatToX (e.loopStartBeat.load()) - viewX;
            const int lx1 = view.beatToX (e.loopEndBeat.load()) - viewX;
            g.setColour (colours::accent.withAlpha (e.loopEnabled.load() ? 0.5f : 0.18f));
            g.fillRect (lx0, 0, juce::jmax (1, lx1 - lx0), getHeight());

            g.setFont (uiFont (11.0f));

            for (int b = firstBeat; b <= lastBeat; ++b)
            {
                const int x = view.beatToX (b) - viewX;
                const bool bar = b % bpb == 0;

                g.setColour (bar ? colours::textDim : colours::outline);
                g.drawVerticalLine (x, bar ? 4.0f : (float) getHeight() - 8.0f, (float) getHeight());

                if (bar)
                {
                    g.setColour (colours::text);
                    g.drawText (juce::String (b / bpb + 1), x + 4, 2, 44, 14, juce::Justification::centredLeft);
                }
            }

            g.setColour (colours::outline);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

            // playhead marker
            const int px = view.beatToX (e.getPositionBeats()) - viewX;
            juce::Path tri;
            tri.addTriangle ((float) px - 5.0f, 0.0f, (float) px + 6.0f, 0.0f, (float) px + 0.5f, 9.0f);
            g.setColour (juce::Colours::white);
            g.fillPath (tri);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const double beat = view.snap (view.xToBeat (e.x + viewX));
            loopMode = e.mods.isCtrlDown() || e.mods.isShiftDown() || e.mods.isRightButtonDown();

            if (loopMode)
                anchor = beat;
            else
                view.engine.setPositionBeats (beat);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const double beat = juce::jmax (0.0, view.snap (view.xToBeat (e.x + viewX)));

            if (loopMode)
            {
                const double s = juce::jmin (anchor, beat);
                double t = juce::jmax (anchor, beat);
                t = juce::jmax (t, s + view.getSnapBeats());
                view.engine.loopStartBeat = s;
                view.engine.loopEndBeat = t;
                view.engine.loopEnabled = true;
                view.canvas->repaint();
                repaint();
            }
            else
            {
                view.engine.setPositionBeats (beat);
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            view.setZoom (view.pixelsPerBeat * (w.deltaY > 0.0f ? 1.15 : 1.0 / 1.15), e.x);
        }

    private:
        ArrangementView& view;
        bool loopMode = false;
        double anchor = 0.0;
    };

    //==============================================================================================
    //  Track header
    //==============================================================================================
    class ArrangementView::Header : public juce::Component, private juce::Timer
    {
    public:
        Header (ArrangementView& v, Track& t) : view (v), track (t)
        {
            name.setText (t.name, juce::dontSendNotification);
            name.setEditable (false, true, false);
            name.setFont (uiFont (14.0f, true));
            name.addMouseListener (this, false);
            name.onTextChange = [this]
            {
                track.name = name.getText();
                view.engine.sendChangeMessage();
            };
            addAndMakeVisible (name);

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
            armButton.onClick  = [this]
            {
                track.armed = armButton.getToggleState();
                if (track.armed.load())
                    view.select (&track, nullptr);
            };

            startTimerHz (8);
            timerCallback();
        }

        ~Header() override { stopTimer(); }

        Track& getTrack() const { return track; }

        void paint (juce::Graphics& g) override
        {
            const bool sel = view.selTrack == &track;
            auto r = getLocalBounds();

            g.fillAll (sel ? colours::panelLight : colours::panel);
            g.setColour (track.colour);
            g.fillRect (r.removeFromLeft (5));

            g.setColour (colours::outline);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
            g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());

            juce::String tag = track.type == Track::Type::audio ? "AUDIO" : "INSTRUMENT";
            if (auto* p = track.getPlugin())
                tag += "  -  " + p->getName();

            g.setColour (colours::textDim);
            g.setFont (uiFont (10.0f, true));
            g.drawText (tag, 14, 32, getWidth() - 22, 14, juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            name.setBounds (12, 6, getWidth() - 22, 24);
            muteButton.setBounds (12, 54, 32, 22);
            soloButton.setBounds (48, 54, 32, 22);
            armButton.setBounds (84, 54, 32, 22);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                showMenu();
                return;
            }

            view.select (&track, nullptr);
        }

    private:
        void showMenu()
        {
            juce::PopupMenu m;
            m.addItem (1, "Rename");
            m.addSeparator();
            m.addItem (2, "Delete Track");

            juce::Component::SafePointer<Header> safe (this);
            auto* v = &view;
            auto* t = &track;

            m.showMenuAsync (juce::PopupMenu::Options(), [safe, v, t] (int result)
            {
                if (result == 1 && safe != nullptr)
                {
                    safe->name.showEditor();
                }
                else if (result == 2)
                {
                    v->select (t, nullptr);
                    v->deleteSelectedTrack();
                }
            });
        }

        void timerCallback() override
        {
            muteButton.setToggleState (track.mute.load(), juce::dontSendNotification);
            soloButton.setToggleState (track.solo.load(), juce::dontSendNotification);
            armButton.setToggleState (track.armed.load(), juce::dontSendNotification);

            if (! name.isBeingEdited() && name.getText() != track.name)
                name.setText (track.name, juce::dontSendNotification);

            repaint (0, 30, getWidth(), 18);
        }

        ArrangementView& view;
        Track& track;
        juce::Label name;
        juce::TextButton muteButton { "M" }, soloButton { "S" }, armButton { "R" };
    };

    //==============================================================================================
    //  Header column (scrolls vertically in sync with the canvas)
    //==============================================================================================
    class ArrangementView::HeaderColumn : public juce::Component
    {
    public:
        explicit HeaderColumn (ArrangementView& v) : view (v)
        {
            addAndMakeVisible (inner);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel.darker (0.3f)); }

        void resized() override { updateLayout(); }

        void setScrollY (int y) { scrollY = y; updateLayout(); }

        void updateLayout()
        {
            const int h = juce::jmax (getHeight() + scrollY, (int) headers.size() * trackHeight);
            inner.setBounds (0, -scrollY, getWidth(), h);

            for (int i = 0; i < headers.size(); ++i)
                headers[i]->setBounds (0, i * trackHeight, getWidth(), trackHeight);
        }

        bool matches() const
        {
            auto& tracks = view.engine.tracks;
            if ((int) tracks.size() != headers.size())
                return false;

            for (int i = 0; i < headers.size(); ++i)
                if (&headers[(int) i]->getTrack() != tracks[(size_t) i].get())
                    return false;

            return true;
        }

        void rebuild()
        {
            headers.clear();

            for (auto& t : view.engine.tracks)
            {
                auto* h = new Header (view, *t);
                headers.add (h);
                inner.addAndMakeVisible (h);
            }

            updateLayout();
        }

        void repaintAll()
        {
            for (auto* h : headers)
                h->repaint();
        }

    private:
        ArrangementView& view;
        juce::Component inner;
        juce::OwnedArray<Header> headers;
        int scrollY = 0;
    };

    //==============================================================================================
    //  ArrangementView
    //==============================================================================================
    ArrangementView::ArrangementView (AudioEngine& e) : engine (e)
    {
        canvas = std::make_unique<Canvas> (*this);
        ruler = std::make_unique<Ruler> (*this);
        headerColumn = std::make_unique<HeaderColumn> (*this);

        viewport.setViewedComponent (canvas.get(), false);
        viewport.setScrollBarsShown (true, true);
        viewport.setScrollBarThickness (12);
        viewport.setWantsKeyboardFocus (false);
        viewport.onVisibleAreaChanged = [this] (juce::Rectangle<int> area)
        {
            ruler->viewX = area.getX();
            ruler->repaint();
            headerColumn->setScrollY (area.getY());
        };

        addAndMakeVisible (viewport);
        addAndMakeVisible (*ruler);
        addAndMakeVisible (*headerColumn);

        for (auto* b : { &addAudioButton, &addSynthButton, &zoomInButton, &zoomOutButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        addAudioButton.onClick = [this]
        {
            if (auto* t = engine.addTrack (Track::Type::audio))
                select (t, nullptr);
        };
        addSynthButton.onClick = [this]
        {
            if (auto* t = engine.addTrack (Track::Type::instrument))
                select (t, nullptr);
        };
        zoomInButton.onClick  = [this] { zoomBy (1.25); };
        zoomOutButton.onClick = [this] { zoomBy (0.8); };

        engine.addChangeListener (this);
        syncHeaders();
        startTimerHz (30);
    }

    ArrangementView::~ArrangementView()
    {
        stopTimer();
        engine.removeChangeListener (this);
        viewport.setViewedComponent (nullptr, false);
    }

    void ArrangementView::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRect (0, 0, headerWidth, rulerHeight);
        g.setColour (colours::outline);
        g.drawHorizontalLine (rulerHeight - 1, 0.0f, (float) headerWidth);
    }

    void ArrangementView::resized()
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (rulerHeight);
        auto corner = top.removeFromLeft (headerWidth).reduced (4, 3);
        ruler->setBounds (top);

        addAudioButton.setBounds (corner.removeFromLeft (62));
        corner.removeFromLeft (4);
        addSynthButton.setBounds (corner.removeFromLeft (62));
        corner.removeFromLeft (10);
        zoomOutButton.setBounds (corner.removeFromLeft (24));
        corner.removeFromLeft (2);
        zoomInButton.setBounds (corner.removeFromLeft (24));

        headerColumn->setBounds (r.removeFromLeft (headerWidth).withTrimmedBottom (12));
        viewport.setBounds (r);
        updateCanvasSize();
    }

    void ArrangementView::updateCanvasSize()
    {
        const int w = juce::jmax (viewport.getMaximumVisibleWidth(), beatToX (juce::jmax (engine.getProjectEndBeat(), 32.0) + 32.0));
        const int h = juce::jmax (viewport.getMaximumVisibleHeight(), (int) engine.tracks.size() * trackHeight + 80);

        if (canvas->getWidth() != w || canvas->getHeight() != h)
            canvas->setSize (w, h);

        headerColumn->updateLayout();
        ruler->repaint();
    }

    void ArrangementView::refreshAll()
    {
        syncHeaders();
        updateCanvasSize();
        canvas->repaint();
        headerColumn->repaintAll();
        ruler->repaint();
    }

    void ArrangementView::syncHeaders()
    {
        if (! headerColumn->matches())
            headerColumn->rebuild();
    }

    void ArrangementView::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        bool selectionChanged = false;

        if (selTrack != nullptr && engine.indexOfTrack (selTrack) < 0)
        {
            selTrack = nullptr;
            selClip = nullptr;
            selectionChanged = true;
        }

        if (selClip != nullptr && engine.findTrackOwning (selClip.get()) == nullptr)
        {
            selClip = nullptr;
            selectionChanged = true;
        }

        refreshAll();

        if (selectionChanged && onSelectionChanged)
            onSelectionChanged();
    }

    void ArrangementView::timerCallback()
    {
        const int x = beatToX (engine.getPositionBeats());
        const int h = canvas->getHeight();

        if (x != lastPlayheadX)
        {
            canvas->overlay.repaint (lastPlayheadX - 3, 0, 8, h);
            canvas->overlay.repaint (x - 3, 0, 8, h);
            ruler->repaint();
            lastPlayheadX = x;
        }

        if (engine.isPlaying() && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        {
            const int vx = viewport.getViewPositionX();
            const int vw = viewport.getMaximumVisibleWidth();

            if (x > vx + vw - 30 || x < vx)
                viewport.setViewPosition (juce::jmax (0, x - 40), viewport.getViewPositionY());
        }
    }

    //----------------------------------------------------------------------------------------------
    void ArrangementView::select (Track* t, std::shared_ptr<Clip> c)
    {
        if (selTrack == t && selClip == c)
            return;

        selTrack = t;
        selClip = std::move (c);
        engine.setLiveTrack (selTrack);

        canvas->repaint();
        headerColumn->repaintAll();

        if (onSelectionChanged)
            onSelectionChanged();
    }

    double ArrangementView::getSnapBeats() const
    {
        if (pixelsPerBeat >= 120.0) return 0.125;
        if (pixelsPerBeat >= 50.0)  return 0.25;
        if (pixelsPerBeat >= 24.0)  return 0.5;
        return 1.0;
    }

    double ArrangementView::snap (double beats) const
    {
        const double s = getSnapBeats();
        return std::round (beats / s) * s;
    }

    void ArrangementView::setZoom (double newPpb, int anchorX)
    {
        newPpb = juce::jlimit (8.0, 400.0, newPpb);
        if (std::abs (newPpb - pixelsPerBeat) < 1.0e-6)
            return;

        const double anchorBeat = (double) (viewport.getViewPositionX() + anchorX) / pixelsPerBeat;
        pixelsPerBeat = newPpb;
        updateCanvasSize();
        viewport.setViewPosition (juce::jmax (0, (int) std::round (anchorBeat * newPpb) - anchorX), viewport.getViewPositionY());
        canvas->repaint();
        ruler->repaint();
    }

    void ArrangementView::zoomBy (double factor)
    {
        setZoom (pixelsPerBeat * factor, viewport.getMaximumVisibleWidth() / 2);
    }

    //----------------------------------------------------------------------------------------------
    void ArrangementView::deleteSelectedClip()
    {
        if (selClip == nullptr)
            return;

        auto clip = selClip;
        select (selTrack, nullptr);
        engine.deleteClip (clip);
    }

    void ArrangementView::duplicateSelectedClip()
    {
        if (selClip == nullptr)
            return;

        if (auto copy = engine.duplicateClip (selClip))
            select (engine.findTrackOwning (copy.get()), copy);
    }

    void ArrangementView::splitSelectedClipAtPlayhead()
    {
        if (selClip == nullptr)
            return;

        if (auto right = engine.splitClip (selClip, engine.getPositionBeats()))
            select (engine.findTrackOwning (right.get()), right);
    }

    void ArrangementView::deleteSelectedTrack()
    {
        if (selTrack == nullptr)
            return;

        auto* t = selTrack;
        select (nullptr, nullptr);
        engine.removeTrack (t);
    }

    void ArrangementView::importFiles (const juce::StringArray& paths, Track* target, double startBeat)
    {
        Track* t = target;

        if (t == nullptr || t->type != Track::Type::audio)
            t = (selTrack != nullptr && selTrack->type == Track::Type::audio) ? selTrack : engine.addTrack (Track::Type::audio);

        if (t == nullptr)
            return;

        double beat = startBeat;
        juce::StringArray failed;

        for (auto& p : paths)
        {
            const juce::File f (p);

            if (auto clip = engine.importAudioClip (*t, f, beat))
            {
                beat = clip->getEndBeat (engine.bpm.load());
                select (t, clip);
            }
            else
            {
                failed.add (f.getFileName());
            }
        }

        if (failed.size() > 0)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed",
                                                    "nux could not read:\n\n" + failed.joinIntoString ("\n"));
    }
}
