#include "ArrangementView.h"
#include "Meter.h"

namespace nux
{
    namespace
    {
        float autoYToDb (int yInLane, int laneH)
        {
            const float norm = 1.0f - juce::jlimit (0.0f, 1.0f, (float) (yInLane - 10) / (float) juce::jmax (1, laneH - 20));
            return juce::jmap (norm, 0.0f, 1.0f, -48.0f, 6.0f);
        }

        float autoDbToY (float db, int laneY, int laneH)
        {
            const float norm = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -48.0f, 6.0f, 0.0f, 1.0f));
            return (float) (laneY + 10) + (1.0f - norm) * (float) (laneH - 20);
        }
    }

    //==============================================================================================
    //  Canvas: scrolling timeline (lanes, grid, clips, fades, automation, playhead)
    //==============================================================================================
    class ArrangementView::Canvas : public juce::Component,
                                    public juce::FileDragAndDropTarget
    {
    public:
        struct Overlay : public juce::Component
        {
            explicit Overlay (ArrangementView& v) : view (v) { setInterceptsMouseClicks (false, false); }

            void paint (juce::Graphics& g) override
            {
                const int x = view.beatToX (view.engine.getPositionBeats());
                g.setColour (view.engine.isRecording() ? colours::record : juce::Colours::white.withAlpha (0.92f));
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
        enum class EdgeHit { none, rightResize, fadeIn, fadeOut };

        struct Hit
        {
            Track* track = nullptr;
            std::shared_ptr<Clip> clip;
            EdgeHit edge = EdgeHit::none;
            int autoPointIndex = -1;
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

        int hitAutomationPoint (const Track& t, int trackIndex, juce::Point<int> p) const
        {
            if (! t.showAutomation)
                return -1;

            const int laneY = trackIndex * trackHeight;
            for (int i = 0; i < (int) t.automation.size(); ++i)
            {
                const float px = (float) view.beatToX (t.automation[(size_t) i].beat);
                const float py = autoDbToY (t.automation[(size_t) i].valueDb, laneY, trackHeight);
                if (p.toFloat().getDistanceFrom ({ px, py }) <= 8.0f)
                    return i;
            }
            return -1;
        }

        Hit pickAt (juce::Point<int> p) const
        {
            Hit hit;
            hit.track = trackAt (p.y);

            if (hit.track == nullptr)
                return hit;

            const int idx = view.engine.indexOfTrack (hit.track);

            if (hit.track->showAutomation)
            {
                hit.autoPointIndex = hitAutomationPoint (*hit.track, idx, p);
                if (hit.autoPointIndex >= 0)
                    return hit;
            }

            for (auto it = hit.track->clips.rbegin(); it != hit.track->clips.rend(); ++it)
            {
                const auto r = clipRect (**it, idx);
                if (r.contains (p))
                {
                    hit.clip = *it;
                    if ((*it)->type == Clip::Type::audio && p.y <= r.getY() + 16)
                    {
                        if (p.x <= r.getX() + 12)       hit.edge = EdgeHit::fadeIn;
                        else if (p.x >= r.getRight() - 12) hit.edge = EdgeHit::fadeOut;
                    }

                    if (hit.edge == EdgeHit::none && p.x >= r.getRight() - 7)
                        hit.edge = EdgeHit::rightResize;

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
            const int bpb = juce::jmax (1, e.beatsPerBar.load());
            const double tempo = e.bpm.load();
            const int numTracks = (int) e.tracks.size();

            g.fillAll (colours::background.darker (0.25f));

            for (int i = 0; i < numTracks; ++i)
            {
                const juce::Rectangle<int> lane (0, i * trackHeight, getWidth(), trackHeight);
                if (! lane.intersects (clipB))
                    continue;

                const bool sel = e.tracks[(size_t) i].get() == view.selTrack;
                g.setColour (sel ? colours::panelLight.withAlpha (0.72f)
                                 : (i % 2 == 0 ? colours::panel.darker (0.12f) : colours::panel.darker (0.28f)));
                g.fillRect (lane);
                g.setColour (colours::outline.withAlpha (0.65f));
                g.drawHorizontalLine (lane.getBottom() - 1, (float) clipB.getX(), (float) clipB.getRight());
            }

            // Grid
            const int firstBeat = juce::jmax (0, (int) std::floor (view.xToBeat (clipB.getX())));
            const int lastBeat  = (int) std::ceil (view.xToBeat (clipB.getRight()));

            for (int b = firstBeat; b <= lastBeat; ++b)
            {
                const int x = view.beatToX (b);
                g.setColour (b % bpb == 0 ? juce::Colour (0x32ffffff) : juce::Colour (0x14ffffff));
                g.drawVerticalLine (x, (float) clipB.getY(), (float) clipB.getBottom());

                if (ppb >= 70.0)
                {
                    g.setColour (juce::Colour (0x0affffff));
                    for (int q = 1; q < 4; ++q)
                        g.drawVerticalLine (view.beatToX ((double) b + q * 0.25), (float) clipB.getY(), (float) clipB.getBottom());
                }
            }

            // Section marker guide lines
            for (const auto& mk : e.markers)
            {
                const int mx = view.beatToX (mk.beat);
                if (mx >= clipB.getX() - 2 && mx <= clipB.getRight() + 2)
                {
                    g.setColour (mk.colour.withAlpha (0.32f));
                    g.drawVerticalLine (mx, (float) clipB.getY(), (float) clipB.getBottom());
                }
            }

            // Loop region
            if (e.loopEnabled.load())
            {
                const int x0 = view.beatToX (e.loopStartBeat.load());
                const int x1 = view.beatToX (e.loopEndBeat.load());
                g.setColour (colours::accent.withAlpha (0.07f));
                g.fillRect (x0, 0, x1 - x0, getHeight());
                g.setColour (colours::accent.withAlpha (0.55f));
                g.drawVerticalLine (x0, 0.0f, (float) getHeight());
                g.drawVerticalLine (x1, 0.0f, (float) getHeight());
            }

            // Clips + Automation
            for (int i = 0; i < numTracks; ++i)
            {
                auto& trk = *e.tracks[(size_t) i];
                for (auto& c : trk.clips)
                {
                    const auto r = clipRect (*c, i);
                    if (r.intersects (clipB))
                        drawClip (g, *c, r, clipB, tempo, c == view.selClip);
                }

                if (trk.showAutomation)
                    drawAutomationOverlay (g, trk, i, clipB);
            }

            if (numTracks == 0)
            {
                g.setColour (colours::textDim);
                g.setFont (uiFont (15.0f));
                g.drawText ("Click +Audio, +Synth or +Drums to start building your track",
                            getLocalBounds().removeFromTop (160), juce::Justification::centred);
            }
        }

        void drawClip (juce::Graphics& g, const Clip& c, juce::Rectangle<int> r, juce::Rectangle<int> clipB,
                       double tempo, bool selected)
        {
            const auto rf = r.toFloat();
            const auto baseCol = c.muted ? colours::textDim : c.colour;

            juce::Path outline;
            outline.addRoundedRectangle (rf, 5.0f);

            g.saveState();
            g.reduceClipRegion (outline);

            g.setColour (baseCol.withAlpha (c.muted ? 0.16f : (selected ? 0.50f : 0.28f)));
            g.fillRect (r);

            auto body = r;
            auto head = body.removeFromTop (17);
            g.setColour (baseCol.withAlpha (c.muted ? 0.45f : 0.92f));
            g.fillRect (head);

            juce::String title = c.name;
            if (c.muted) title << "  [M]";
            if (c.reversed && c.type == Clip::Type::audio) title << "  [REV]";
            if (std::abs (c.gainDb) >= 0.1f && c.type == Clip::Type::audio)
                title << "  " << (c.gainDb > 0.0f ? "+" : "") << juce::String (c.gainDb, 1) << "dB";
            if (c.pitchSemitones != 0)
                title << "  " << (c.pitchSemitones > 0 ? "+" : "") << juce::String (c.pitchSemitones) << "st";

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.setFont (uiFont (10.5f, true));
            g.drawText (title, head.reduced (6, 0), juce::Justification::centredLeft, true);

            if (c.type == Clip::Type::audio)
            {
                drawWaveform (g, c, body, clipB, tempo, baseCol);
                drawFades (g, c, r);
            }
            else
            {
                drawNotes (g, c, body, baseCol);
            }

            g.restoreState();

            g.setColour (selected ? juce::Colours::white : baseCol);
            g.drawRoundedRectangle (rf.reduced (0.5f), 5.0f, selected ? 1.7f : 1.0f);
        }

        void drawFades (juce::Graphics& g, const Clip& c, juce::Rectangle<int> r) const
        {
            const int fadeInPx  = (int) std::round (c.fadeInBeats  * view.pixelsPerBeat);
            const int fadeOutPx = (int) std::round (c.fadeOutBeats * view.pixelsPerBeat);

            if (fadeInPx > 2)
            {
                juce::Path p;
                p.startNewSubPath ((float) r.getX(), (float) r.getY());
                p.lineTo ((float) (r.getX() + fadeInPx), (float) r.getY());
                p.quadraticTo ((float) r.getX() + (float) fadeInPx * 0.45f, (float) r.getY() + (float) r.getHeight() * 0.25f,
                               (float) r.getX(), (float) r.getBottom());
                p.closeSubPath();
                g.setColour (juce::Colours::black.withAlpha (0.38f));
                g.fillPath (p);
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.drawLine ((float) r.getX(), (float) r.getBottom(),
                            (float) (r.getX() + fadeInPx), (float) r.getY(), 1.3f);
            }

            if (fadeOutPx > 2)
            {
                juce::Path p;
                p.startNewSubPath ((float) r.getRight(), (float) r.getY());
                p.lineTo ((float) (r.getRight() - fadeOutPx), (float) r.getY());
                p.quadraticTo ((float) r.getRight() - (float) fadeOutPx * 0.45f, (float) r.getY() + (float) r.getHeight() * 0.25f,
                               (float) r.getRight(), (float) r.getBottom());
                p.closeSubPath();
                g.setColour (juce::Colours::black.withAlpha (0.38f));
                g.fillPath (p);
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.drawLine ((float) (r.getRight() - fadeOutPx), (float) r.getY(),
                            (float) r.getRight(), (float) r.getBottom(), 1.3f);
            }

            // Corner fade grab handles
            g.setColour (juce::Colours::white.withAlpha (0.65f));
            g.fillRect (r.getX() + 2, r.getY() + 2, 5, 5);
            g.fillRect (r.getRight() - 7, r.getY() + 2, 5, 5);
        }

        void drawWaveform (juce::Graphics& g, const Clip& c, juce::Rectangle<int> body,
                           juce::Rectangle<int> clipB, double tempo, juce::Colour baseCol)
        {
            if (c.audio == nullptr || c.audio->peakMax.empty())
                return;

            const auto& d = *c.audio;
            const int x0 = juce::jmax (body.getX(), clipB.getX());
            const int x1 = juce::jmin (body.getRight(), clipB.getRight());
            const float midY = (float) body.getCentreY();
            const float halfH = (float) body.getHeight() * 0.5f - 2.0f;
            const double rate = c.getPitchRatio();
            const double secPerPx = (60.0 / tempo / view.pixelsPerBeat) * rate;
            const double peaksPerSec = d.sampleRate / (double) AudioData::samplesPerPeak;
            const int numPeaks = (int) d.peakMax.size();
            const float gainScale = juce::jlimit (0.1f, 3.5f, juce::Decibels::decibelsToGain (c.gainDb));

            g.setColour (baseCol.brighter (0.55f).withAlpha (0.90f));

            for (int x = x0; x < x1; ++x)
            {
                const int relX = c.reversed ? (body.getRight() - 1 - x) : (x - body.getX());
                const double t0 = (double) relX * secPerPx + c.offsetSeconds;
                const int p0 = (int) (t0 * peaksPerSec);
                if (p0 < 0 || p0 >= numPeaks)
                    continue;

                const int p1 = juce::jmin (numPeaks, juce::jmax (p0 + 1, (int) ((t0 + secPerPx) * peaksPerSec)));
                float lo = 0.0f, hi = 0.0f;

                for (int p = juce::jmax (0, p0); p < p1; ++p)
                {
                    lo = juce::jmin (lo, d.peakMin[(size_t) p]);
                    hi = juce::jmax (hi, d.peakMax[(size_t) p]);
                }

                lo = juce::jlimit (-1.0f, 1.0f, lo * gainScale);
                hi = juce::jlimit (-1.0f, 1.0f, hi * gainScale);

                const float top = midY - hi * halfH;
                const float bottom = midY - lo * halfH;
                g.fillRect ((float) x, top, 1.0f, juce::jmax (1.0f, bottom - top));
            }
        }

        void drawNotes (juce::Graphics& g, const Clip& c, juce::Rectangle<int> body, juce::Colour baseCol)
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
            g.setColour (baseCol.brighter (0.65f));

            for (auto& n : c.notes)
            {
                const float x = (float) body.getX() + (float) (n.startBeat * view.pixelsPerBeat);
                const float w = juce::jmax (2.0f, (float) (n.lengthBeats * view.pixelsPerBeat) - 1.0f);
                const float y = (float) body.getY() + 2.0f + (float) (hi - n.note) * rowH;
                g.fillRect (x, y, w, juce::jmax (2.0f, rowH - 0.5f));
            }
        }

        void drawAutomationOverlay (juce::Graphics& g, const Track& t, int trackIndex, juce::Rectangle<int> clipB) const
        {
            const int laneY = trackIndex * trackHeight;
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRect (clipB.getX(), laneY, clipB.getWidth(), trackHeight);

            const float unityY = autoDbToY (0.0f, laneY, trackHeight);
            g.setColour (colours::outline.brighter (0.25f));
            g.drawHorizontalLine ((int) std::round (unityY), (float) clipB.getX(), (float) clipB.getRight());

            juce::Path curve;
            if (t.automation.empty())
            {
                const float y = autoDbToY (t.volumeDb.load(), laneY, trackHeight);
                curve.startNewSubPath ((float) clipB.getX(), y);
                curve.lineTo ((float) clipB.getRight(), y);
            }
            else
            {
                const float firstX = (float) view.beatToX (t.automation.front().beat);
                const float firstY = autoDbToY (t.automation.front().valueDb, laneY, trackHeight);
                curve.startNewSubPath (0.0f, firstY);
                curve.lineTo (firstX, firstY);

                for (size_t i = 1; i < t.automation.size(); ++i)
                {
                    const float px = (float) view.beatToX (t.automation[i].beat);
                    const float py = autoDbToY (t.automation[i].valueDb, laneY, trackHeight);
                    curve.lineTo (px, py);
                }

                const float lastY = autoDbToY (t.automation.back().valueDb, laneY, trackHeight);
                curve.lineTo ((float) getWidth(), lastY);
            }

            g.setColour (colours::accent2.withAlpha (0.92f));
            g.strokePath (curve, juce::PathStrokeType (2.0f));

            for (const auto& pt : t.automation)
            {
                const float px = (float) view.beatToX (pt.beat);
                const float py = autoDbToY (pt.valueDb, laneY, trackHeight);
                g.setColour (colours::background);
                g.fillEllipse (px - 5.0f, py - 5.0f, 10.0f, 10.0f);
                g.setColour (colours::accent2);
                g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
            }
        }

        //------------------------------------------------------------------------------------------
        enum class DragMode { none, move, resize, fadeIn, fadeOut, automation };
        DragMode dragMode = DragMode::none;
        std::shared_ptr<Clip> dragClip;
        Track* autoDragTrack = nullptr;
        int    autoDragIdx   = -1;
        double grabOffset    = 0.0;
        bool   pushedUndo    = false;

        void mouseDown (const juce::MouseEvent& e) override
        {
            pushedUndo = false;
            auto hit = pickAt (e.getPosition());

            // Automation editing when showAutomation is enabled on the track
            if (hit.track != nullptr && hit.track->showAutomation && hit.clip == nullptr)
            {
                view.select (hit.track, nullptr);
                const int laneIdx = view.engine.indexOfTrack (hit.track);
                const int ptIdx = hitAutomationPoint (*hit.track, laneIdx, e.getPosition());

                if (e.mods.isPopupMenu())
                {
                    if (ptIdx >= 0)
                    {
                        view.engine.pushUndoState ("Delete Automation Point");
                        const juce::ScopedLock sl (view.engine.lock);
                        hit.track->removeAutomationPoint (ptIdx);
                        repaint();
                    }
                    return;
                }

                view.engine.pushUndoState ("Edit Volume Automation");
                pushedUndo = true;
                autoDragTrack = hit.track;
                dragMode = DragMode::automation;

                const double beat = juce::jmax (0.0, view.snap (view.xToBeat (e.x)));
                const float db = autoYToDb (e.y - laneIdx * trackHeight, trackHeight);
                {
                    const juce::ScopedLock sl (view.engine.lock);
                    if (ptIdx >= 0)
                    {
                        hit.track->automation[(size_t) ptIdx].valueDb = db;
                        autoDragIdx = ptIdx;
                    }
                    else
                    {
                        hit.track->setAutomationPoint (beat, db);
                        autoDragIdx = hitAutomationPoint (*hit.track, laneIdx, e.getPosition());
                    }
                }
                repaint();
                return;
            }

            if (hit.autoPointIndex >= 0 && hit.track != nullptr)
            {
                if (e.mods.isPopupMenu())
                {
                    view.engine.pushUndoState ("Delete Automation Point");
                    const juce::ScopedLock sl (view.engine.lock);
                    hit.track->removeAutomationPoint (hit.autoPointIndex);
                    repaint();
                    return;
                }

                view.engine.pushUndoState ("Move Automation Point");
                pushedUndo = true;
                autoDragTrack = hit.track;
                autoDragIdx = hit.autoPointIndex;
                dragMode = DragMode::automation;
                return;
            }

            if (hit.clip != nullptr)
            {
                view.select (hit.track, hit.clip);

                if (e.mods.isPopupMenu())
                {
                    showClipMenu (hit.clip);
                    return;
                }

                dragClip = hit.clip;
                if (hit.edge == EdgeHit::fadeIn)            dragMode = DragMode::fadeIn;
                else if (hit.edge == EdgeHit::fadeOut)      dragMode = DragMode::fadeOut;
                else if (hit.edge == EdgeHit::rightResize)  dragMode = DragMode::resize;
                else                                        dragMode = DragMode::move;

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
            if (dragMode == DragMode::automation && autoDragTrack != nullptr)
            {
                const int laneIdx = view.engine.indexOfTrack (autoDragTrack);
                if (laneIdx < 0)
                    return;

                const double beat = juce::jmax (0.0, view.xToBeat (e.x));
                const float db = autoYToDb (e.y - laneIdx * trackHeight, trackHeight);

                const juce::ScopedLock sl (view.engine.lock);
                if (autoDragIdx >= 0 && autoDragIdx < (int) autoDragTrack->automation.size())
                {
                    autoDragTrack->automation[(size_t) autoDragIdx].beat = beat;
                    autoDragTrack->automation[(size_t) autoDragIdx].valueDb = db;
                    std::sort (autoDragTrack->automation.begin(), autoDragTrack->automation.end(),
                               [] (const AutomationPoint& a, const AutomationPoint& b) { return a.beat < b.beat; });
                    autoDragIdx = hitAutomationPoint (*autoDragTrack, laneIdx,
                                                      { view.beatToX (beat), (int) autoDbToY (db, laneIdx * trackHeight, trackHeight) });
                }
                repaint();
                return;
            }

            if (dragClip == nullptr || dragMode == DragMode::none)
                return;

            if (! pushedUndo)
            {
                view.engine.pushUndoState ("Edit Clip");
                pushedUndo = true;
            }

            auto& eng = view.engine;

            if (dragMode == DragMode::move)
            {
                const double newStart = juce::jmax (0.0, view.snap (view.xToBeat (e.x) - grabOffset));

                Track* owner = eng.findTrackOwning (dragClip.get());
                Track* target = trackAt (juce::jlimit (0, juce::jmax (0, getHeight() - 1),
                                                       juce::jlimit (0, (int) eng.tracks.size() * trackHeight - 1, e.y)));
                if (target == nullptr)
                    target = owner;

                if (owner != nullptr && target != nullptr)
                {
                    eng.moveClip (dragClip, *target, newStart);
                    if (auto* now = eng.findTrackOwning (dragClip.get()))
                        view.select (now, dragClip);
                }
            }
            else if (dragMode == DragMode::resize)
            {
                const double length = view.snap (view.xToBeat (e.x) - dragClip->startBeat);
                eng.setClipLength (dragClip, juce::jmax (juce::jmax (0.125, view.getSnapBeats()), length));
            }
            else if (dragMode == DragMode::fadeIn)
            {
                const double total = dragClip->getLengthBeats (eng.bpm.load());
                const juce::ScopedLock sl (eng.lock);
                dragClip->fadeInBeats = juce::jlimit (0.0, total * 0.85, view.xToBeat (e.x) - dragClip->startBeat);
                repaint();
            }
            else if (dragMode == DragMode::fadeOut)
            {
                const double total = dragClip->getLengthBeats (eng.bpm.load());
                const double endB  = dragClip->startBeat + total;
                const juce::ScopedLock sl (eng.lock);
                dragClip->fadeOutBeats = juce::jlimit (0.0, total * 0.85, endB - view.xToBeat (e.x));
                repaint();
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            dragMode = DragMode::none;
            dragClip = nullptr;
            autoDragTrack = nullptr;
            autoDragIdx = -1;
            pushedUndo = false;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto hit = pickAt (e.getPosition());
            if (hit.autoPointIndex >= 0)
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            else if (hit.clip != nullptr && hit.edge != EdgeHit::none)
                setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
            else
                setMouseCursor (juce::MouseCursor::NormalCursor);
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto hit = pickAt (e.getPosition());

            if (hit.clip != nullptr)
            {
                if (hit.clip->type == Clip::Type::midi && view.onOpenClip)
                    view.onOpenClip (hit.clip);
                return;
            }

            if (hit.track == nullptr)
                return;

            const int bpb = juce::jmax (1, view.engine.beatsPerBar.load());
            const double start = std::floor (view.xToBeat (e.x) / bpb) * bpb;

            if (hit.track->type == Track::Type::instrument)
            {
                view.engine.pushUndoState ("Create MIDI Clip");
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

            m.addItem (5, clip->muted ? "Unmute Clip" : "Mute Clip");

            if (clip->type == Clip::Type::audio)
            {
                m.addItem (6, "Reverse Audio", true, clip->reversed);

                juce::PopupMenu gainMenu;
                static constexpr float gains[7] = { -12.0f, -6.0f, -3.0f, 0.0f, 3.0f, 6.0f, 9.0f };
                for (int i = 0; i < 7; ++i)
                {
                    const juce::String lbl = (std::abs (gains[i]) < 0.01f) ? "0.0 dB  (Unity)"
                                           : ((gains[i] > 0.0f ? "+" : "") + juce::String (gains[i], 1) + " dB");
                    gainMenu.addItem (100 + i, lbl, true, std::abs (clip->gainDb - gains[i]) < 0.2f);
                }
                m.addSubMenu ("Clip Gain", gainMenu);
            }

            {
                juce::PopupMenu pitchMenu;
                static constexpr int semis[9] = { -12, -7, -5, -1, 0, 1, 5, 7, 12 };
                for (int i = 0; i < 9; ++i)
                {
                    const juce::String lbl = (semis[i] == 0) ? "0 st  (Original)"
                                           : ((semis[i] > 0 ? "+" : "") + juce::String (semis[i]) + " semitones");
                    pitchMenu.addItem (200 + i, lbl, true, clip->pitchSemitones == semis[i]);
                }
                m.addSubMenu ("Transpose / Pitch", pitchMenu);
            }

            m.addSeparator();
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

                if (result == 1 && v.onOpenClip)      { v.onOpenClip (clip); return; }
                if (result == 2)                      { v.splitSelectedClipAtPlayhead(); return; }
                if (result == 3)                      { v.duplicateSelectedClip(); return; }
                if (result == 4)                      { v.deleteSelectedClip(); return; }
                if (result == 5)                      { v.toggleMuteSelectedClip(); return; }

                if (result == 6)
                {
                    v.engine.pushUndoState ("Reverse Audio Clip");
                    {
                        const juce::ScopedLock sl (v.engine.lock);
                        clip->reversed = ! clip->reversed;
                    }
                    v.refreshAll();
                    return;
                }

                if (result >= 100 && result < 107)
                {
                    static constexpr float gains[7] = { -12.0f, -6.0f, -3.0f, 0.0f, 3.0f, 6.0f, 9.0f };
                    v.engine.pushUndoState ("Change Clip Gain");
                    {
                        const juce::ScopedLock sl (v.engine.lock);
                        clip->gainDb = gains[result - 100];
                    }
                    v.refreshAll();
                    return;
                }

                if (result >= 200 && result < 209)
                {
                    static constexpr int semis[9] = { -12, -7, -5, -1, 0, 1, 5, 7, 12 };
                    v.engine.pushUndoState ("Transpose Clip");
                    {
                        const juce::ScopedLock sl (v.engine.lock);
                        clip->pitchSemitones = semis[result - 200];
                    }
                    v.refreshAll();
                }
            });
        }

        void showLaneMenu (Track* track, double beat)
        {
            juce::PopupMenu m;
            if (track->type == Track::Type::audio)
                m.addItem (1, "Import audio here...");
            else
            {
                m.addItem (2, "New MIDI clip here");
                m.addItem (3, "Paste Step Sequencer pattern here");
            }
            m.addSeparator();
            m.addItem (4, track->showAutomation ? "Hide Volume Automation Lane" : "Show Volume Automation Lane");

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
                    v.engine.pushUndoState ("New MIDI Clip");
                    const int bpb = juce::jmax (1, v.engine.beatsPerBar.load());
                    if (auto clip = v.engine.addMidiClip (*track, std::floor (beat / bpb) * bpb, (double) bpb))
                        v.select (track, clip);
                }
                else if (result == 3)
                {
                    v.engine.pushUndoState ("Commit Step Pattern");
                    const int bpb = juce::jmax (1, v.engine.beatsPerBar.load());
                    if (auto clip = v.engine.commitStepPatternToClip (*track, std::floor (beat / bpb) * bpb, 2))
                        v.select (track, clip);
                }
                else if (result == 4)
                {
                    track->showAutomation = ! track->showAutomation;
                    v.refreshAll();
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
    //  Ruler (bars, loop bracket, timeline section markers)
    //==============================================================================================
    class ArrangementView::Ruler : public juce::Component
    {
    public:
        explicit Ruler (ArrangementView& v) : view (v) {}

        int viewX = 0;

        int markerAt (int localX) const
        {
            for (int i = 0; i < (int) view.engine.markers.size(); ++i)
            {
                const int mx = view.beatToX (view.engine.markers[(size_t) i].beat) - viewX;
                if (localX >= mx - 2 && localX <= mx + 52)
                    return i;
            }
            return -1;
        }

        void paint (juce::Graphics& g) override
        {
            auto& e = view.engine;
            g.fillAll (colours::panel);

            const int bpb = juce::jmax (1, e.beatsPerBar.load());
            const int firstBeat = juce::jmax (0, (int) std::floor (view.xToBeat (viewX)));
            const int lastBeat  = (int) std::ceil (view.xToBeat (viewX + getWidth()));

            const int lx0 = view.beatToX (e.loopStartBeat.load()) - viewX;
            const int lx1 = view.beatToX (e.loopEndBeat.load()) - viewX;
            g.setColour (colours::accent.withAlpha (e.loopEnabled.load() ? 0.42f : 0.14f));
            g.fillRect (lx0, 0, juce::jmax (1, lx1 - lx0), getHeight());

            g.setFont (uiFont (11.0f, true));

            for (int b = firstBeat; b <= lastBeat; ++b)
            {
                const int x = view.beatToX (b) - viewX;
                const bool bar = b % bpb == 0;

                g.setColour (bar ? colours::textDim : colours::outline);
                g.drawVerticalLine (x, bar ? 4.0f : (float) getHeight() - 7.0f, (float) getHeight());

                if (bar)
                {
                    g.setColour (colours::text);
                    g.drawText (juce::String (b / bpb + 1), x + 4, 15, 42, 14, juce::Justification::centredLeft);
                }
            }

            // Timeline section marker flags
            g.setFont (uiFont (9.5f, true));
            for (const auto& mk : e.markers)
            {
                const int mx = view.beatToX (mk.beat) - viewX;
                if (mx < -80 || mx > getWidth() + 20)
                    continue;

                const int pillW = juce::jlimit (36, 84, 14 + (int) mk.name.length() * 6);
                juce::Rectangle<float> pill ((float) mx, 2.0f, (float) pillW, 13.0f);
                g.setColour (mk.colour.withAlpha (0.92f));
                g.fillRoundedRectangle (pill, 3.0f);
                g.setColour (juce::Colours::black.withAlpha (0.85f));
                g.drawText (mk.name, pill.toNearestInt().reduced (4, 0), juce::Justification::centredLeft, true);
            }

            g.setColour (colours::outline);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

            // Playhead triangle
            const int px = view.beatToX (e.getPositionBeats()) - viewX;
            juce::Path tri;
            tri.addTriangle ((float) px - 5.5f, 0.0f, (float) px + 6.5f, 0.0f, (float) px + 0.5f, 10.0f);
            g.setColour (juce::Colours::white);
            g.fillPath (tri);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const double clickedBeat = juce::jmax (0.0, view.snap (view.xToBeat (e.x + viewX)));

            if (e.mods.isPopupMenu())
            {
                showRulerMenu (clickedBeat, markerAt (e.x));
                return;
            }

            if (e.y <= 15)
            {
                const int mkIdx = markerAt (e.x);
                if (mkIdx >= 0)
                {
                    view.engine.setPositionBeats (view.engine.markers[(size_t) mkIdx].beat);
                    return;
                }
            }

            loopMode = e.mods.isCtrlDown() || e.mods.isShiftDown();
            if (loopMode)
                anchor = clickedBeat;
            else
                view.engine.setPositionBeats (clickedBeat);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const double beat = juce::jmax (0.0, view.snap (view.xToBeat (e.x + viewX)));

            if (loopMode)
            {
                const double s = juce::jmin (anchor, beat);
                double t = juce::jmax (anchor, beat);
                t = juce::jmax (t, s + juce::jmax (0.25, view.getSnapBeats()));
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
        void showRulerMenu (double beat, int hitMarkerIdx)
        {
            juce::PopupMenu m;
            m.addItem (1, "Add Section Marker Here...");
            if (hitMarkerIdx >= 0)
                m.addItem (2, "Delete Marker '" + view.engine.markers[(size_t) hitMarkerIdx].name + "'");

            m.addSeparator();
            m.addItem (3, "Set Loop to Project Length");

            if (! view.engine.markers.empty())
            {
                m.addSeparator();
                m.addSectionHeader ("Jump to Marker");
                for (int i = 0; i < (int) view.engine.markers.size(); ++i)
                    m.addItem (100 + i, view.engine.markers[(size_t) i].name);
            }

            juce::Component::SafePointer<Ruler> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, beat, hitMarkerIdx] (int res)
            {
                if (safe == nullptr || res == 0)
                    return;

                auto& v = safe->view;
                if (res == 1)
                {
                    v.promptAddMarkerAt (beat);
                }
                else if (res == 2 && hitMarkerIdx >= 0)
                {
                    v.engine.pushUndoState ("Delete Marker");
                    v.engine.removeMarker (hitMarkerIdx);
                }
                else if (res == 3)
                {
                    const double endB = juce::jmax (4.0, v.engine.getProjectEndBeat());
                    v.engine.loopStartBeat = 0.0;
                    v.engine.loopEndBeat = endB;
                    v.engine.loopEnabled = true;
                    v.refreshAll();
                }
                else if (res >= 100 && res - 100 < (int) v.engine.markers.size())
                {
                    v.engine.setPositionBeats (v.engine.markers[(size_t) (res - 100)].beat);
                }
            });
        }

        ArrangementView& view;
        bool loopMode = false;
        double anchor = 0.0;
    };

    //==============================================================================================
    //  Track header (colour swatch, name, subtitle, M/S/R/A buttons, mini stereo meter)
    //==============================================================================================
    class ArrangementView::Header : public juce::Component, private juce::Timer
    {
    public:
        Header (ArrangementView& v, Track& t)
            : view (v), track (t), miniMeter (t.peakL, t.peakR)
        {
            name.setText (t.name, juce::dontSendNotification);
            name.setEditable (false, true, false);
            name.setFont (uiFont (13.5f, true));
            name.addMouseListener (this, false);
            name.onTextChange = [this]
            {
                track.name = name.getText();
                view.engine.sendChangeMessage();
            };
            addAndMakeVisible (name);

            for (auto* b : { &muteButton, &soloButton, &armButton, &autoButton })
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
            autoButton.setColour (juce::TextButton::buttonOnColourId, colours::accent);

            muteButton.onClick = [this] { track.mute = muteButton.getToggleState(); };
            soloButton.onClick = [this] { track.solo = soloButton.getToggleState(); };
            armButton.onClick  = [this]
            {
                track.armed = armButton.getToggleState();
                if (track.armed.load())
                    view.select (&track, nullptr);
            };
            autoButton.onClick = [this]
            {
                track.showAutomation = autoButton.getToggleState();
                view.canvas->repaint();
            };

            addAndMakeVisible (miniMeter);

            startTimerHz (10);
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
            g.fillRect (r.removeFromLeft (7));

            g.setColour (colours::outline);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
            g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());

            juce::String tag;
            if (track.type == Track::Type::audio)
                tag = "AUDIO";
            else if (track.synthParams.mode.load() == 1)
                tag = "808 DRUM KIT";
            else
                tag = "POLY SYNTH";

            if (auto* p = track.getPrimaryPlugin())
                tag += "  •  " + p->getName();

            g.setColour (colours::textDim);
            g.setFont (uiFont (10.0f, true));
            g.drawText (tag, 14, 31, getWidth() - 34, 14, juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            name.setBounds (12, 6, getWidth() - 32, 22);
            muteButton.setBounds (14, 54, 30, 22);
            soloButton.setBounds (48, 54, 30, 22);
            armButton.setBounds  (82, 54, 30, 22);
            autoButton.setBounds (116, 54, 30, 22);
            miniMeter.setBounds (getWidth() - 15, 8, 8, getHeight() - 16);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.x < 10 || e.mods.isPopupMenu())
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
            m.addItem (1, "Rename Track");
            m.addItem (3, track.showAutomation ? "Hide Volume Automation" : "Show Volume Automation");

            juce::PopupMenu colMenu;
            static constexpr const char* colNames[kNumPaletteColours] =
            {
                "Neon Violet", "Studio Mint", "Coral Pink", "Warm Amber",
                "Sky Cyan", "Lime Pulse", "Punch Red", "Soft Indigo",
                "Electric Blue", "Magenta", "Solar Yellow", "Aqua Glow"
            };
            for (int i = 0; i < kNumPaletteColours; ++i)
                colMenu.addItem (100 + i, colNames[i]);
            m.addSubMenu ("Track Colour", colMenu);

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
                else if (result == 3 && safe != nullptr)
                {
                    t->showAutomation = ! t->showAutomation;
                    v->refreshAll();
                }
                else if (result >= 100 && result < 100 + kNumPaletteColours)
                {
                    v->engine.pushUndoState ("Change Track Colour");
                    const auto newCol = trackColour (result - 100);
                    t->colour = newCol;
                    for (auto& c : t->clips)
                        c->colour = newCol;
                    v->engine.sendChangeMessage();
                }
            });
        }

        void timerCallback() override
        {
            muteButton.setToggleState (track.mute.load(), juce::dontSendNotification);
            soloButton.setToggleState (track.solo.load(), juce::dontSendNotification);
            armButton.setToggleState  (track.armed.load(), juce::dontSendNotification);
            autoButton.setToggleState (track.showAutomation, juce::dontSendNotification);

            if (! name.isBeingEdited() && name.getText() != track.name)
                name.setText (track.name, juce::dontSendNotification);

            repaint (0, 29, getWidth() - 20, 18);
        }

        ArrangementView& view;
        Track& track;
        juce::Label name;
        juce::TextButton muteButton { "M" }, soloButton { "S" }, armButton { "R" }, autoButton { "A" };
        Meter miniMeter;
    };

    //==============================================================================================
    //  HeaderColumn
    //==============================================================================================
    class ArrangementView::HeaderColumn : public juce::Component
    {
    public:
        explicit HeaderColumn (ArrangementView& v) : view (v)
        {
            addAndMakeVisible (inner);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel.darker (0.28f)); }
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

        for (auto* b : { &addAudioButton, &addSynthButton, &addDrumButton, &zoomInButton, &zoomOutButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        snapBox.addItemList ({ "Auto", "Bar", "1/2", "1/4", "1/8", "1/16", "Off" }, 1);
        snapBox.setSelectedId (1, juce::dontSendNotification);
        snapBox.setWantsKeyboardFocus (false);
        snapBox.onChange = [this] { snapModeId = snapBox.getSelectedId(); };
        addAndMakeVisible (snapBox);

        addAudioButton.onClick = [this]
        {
            engine.pushUndoState ("Add Audio Track");
            if (auto* t = engine.addTrack (Track::Type::audio))
                select (t, nullptr);
        };
        addSynthButton.onClick = [this]
        {
            engine.pushUndoState ("Add Synth Track");
            if (auto* t = engine.addTrack (Track::Type::instrument))
                select (t, nullptr);
        };
        addDrumButton.onClick = [this]
        {
            engine.pushUndoState ("Add Drum Track");
            if (auto* t = engine.addDrumTrack())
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
        g.drawVerticalLine (headerWidth - 1, 0.0f, (float) rulerHeight);
    }

    void ArrangementView::resized()
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (rulerHeight);
        auto corner = top.removeFromLeft (headerWidth).reduced (4, 4);
        ruler->setBounds (top);

        addAudioButton.setBounds (corner.removeFromLeft (50));
        corner.removeFromLeft (3);
        addSynthButton.setBounds (corner.removeFromLeft (50));
        corner.removeFromLeft (3);
        addDrumButton.setBounds  (corner.removeFromLeft (54));
        corner.removeFromLeft (4);
        snapBox.setBounds        (corner.removeFromLeft (60));
        corner.removeFromLeft (4);
        zoomOutButton.setBounds  (corner.removeFromLeft (19));
        corner.removeFromLeft (2);
        zoomInButton.setBounds   (corner.removeFromLeft (19));

        headerColumn->setBounds (r.removeFromLeft (headerWidth).withTrimmedBottom (12));
        viewport.setBounds (r);
        updateCanvasSize();
    }

    void ArrangementView::updateCanvasSize()
    {
        const int w = juce::jmax (viewport.getMaximumVisibleWidth(),
                                  beatToX (juce::jmax (engine.getProjectEndBeat(), 32.0) + 32.0));
        const int h = juce::jmax (viewport.getMaximumVisibleHeight(),
                                  (int) engine.tracks.size() * trackHeight + 80);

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
        switch (snapModeId)
        {
            case 2: return (double) juce::jmax (1, engine.beatsPerBar.load());
            case 3: return 2.0;
            case 4: return 1.0;
            case 5: return 0.5;
            case 6: return 0.25;
            case 7: return 0.0; // Off
            default: break;
        }

        if (pixelsPerBeat >= 120.0) return 0.125;
        if (pixelsPerBeat >= 50.0)  return 0.25;
        if (pixelsPerBeat >= 24.0)  return 0.5;
        return 1.0;
    }

    double ArrangementView::snap (double beats) const
    {
        const double s = getSnapBeats();
        if (s <= 1.0e-6)
            return beats;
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
        viewport.setViewPosition (juce::jmax (0, (int) std::round (anchorBeat * newPpb) - anchorX),
                                  viewport.getViewPositionY());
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

        engine.pushUndoState ("Delete Clip");
        auto clip = selClip;
        select (selTrack, nullptr);
        engine.deleteClip (clip);
    }

    void ArrangementView::duplicateSelectedClip()
    {
        if (selClip == nullptr)
            return;

        engine.pushUndoState ("Duplicate Clip");
        if (auto copy = engine.duplicateClip (selClip))
            select (engine.findTrackOwning (copy.get()), copy);
    }

    void ArrangementView::splitSelectedClipAtPlayhead()
    {
        if (selClip == nullptr)
            return;

        engine.pushUndoState ("Split Clip");
        if (auto right = engine.splitClip (selClip, engine.getPositionBeats()))
            select (engine.findTrackOwning (right.get()), right);
    }

    void ArrangementView::toggleMuteSelectedClip()
    {
        if (selClip == nullptr)
            return;

        engine.pushUndoState ("Mute / Unmute Clip");
        {
            const juce::ScopedLock sl (engine.lock);
            selClip->muted = ! selClip->muted;
        }
        refreshAll();
    }

    void ArrangementView::deleteSelectedTrack()
    {
        if (selTrack == nullptr)
            return;

        engine.pushUndoState ("Delete Track");
        auto* t = selTrack;
        select (nullptr, nullptr);
        engine.removeTrack (t);
    }

    void ArrangementView::promptAddMarkerAt (double beat)
    {
        auto* aw = new juce::AlertWindow ("Add Section Marker",
                                          "Enter a name for the marker at beat " + juce::String (beat, 1) + ":",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", "CHORUS", "Marker Label:");
        aw->addButton ("Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        juce::Component::SafePointer<ArrangementView> safe (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, beat] (int res)
        {
            if (safe != nullptr && res == 1)
            {
                const auto txt = aw->getTextEditorContents ("name").trim();
                safe->engine.pushUndoState ("Add Marker");
                safe->engine.addMarker (beat, txt.isEmpty() ? "SECTION" : txt);
            }
            delete aw;
        }), false);
    }

    void ArrangementView::importFiles (const juce::StringArray& paths, Track* target, double startBeat)
    {
        engine.pushUndoState ("Import Audio");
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
