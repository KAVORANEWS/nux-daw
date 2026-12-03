#pragma once

#include "../Engine/AudioEngine.h"
#include "NuxLookAndFeel.h"
#include "SyncViewport.h"

namespace nux
{
    /** Track headers + marker ruler + scrolling timeline with clips, fades and automation curves. */
    class ArrangementView : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
    {
    public:
        static constexpr int trackHeight = 86;
        static constexpr int rulerHeight = 32;
        static constexpr int headerWidth = 276;

        explicit ArrangementView (AudioEngine& e);
        ~ArrangementView() override;

        void paint (juce::Graphics& g) override;
        void resized() override;

        // --- selection ---
        Track* getSelectedTrack() const                 { return selTrack; }
        std::shared_ptr<Clip> getSelectedClip() const   { return selClip; }
        void select (Track* t, std::shared_ptr<Clip> c);

        std::function<void()>                       onSelectionChanged;
        std::function<void (std::shared_ptr<Clip>)> onOpenClip;
        std::function<void (Track*, double)>        onRequestImport;

        // --- editing commands ---
        void deleteSelectedClip();
        void duplicateSelectedClip();
        void splitSelectedClipAtPlayhead();
        void toggleMuteSelectedClip();
        void deleteSelectedTrack();
        void promptAddMarkerAt (double beat);
        void importFiles (const juce::StringArray& paths, Track* target, double startBeat);

        // --- geometry ---
        double getSnapBeats() const;
        double snap (double beats) const;
        double xToBeat (int x) const    { return (double) x / pixelsPerBeat; }
        int    beatToX (double b) const { return (int) std::round (b * pixelsPerBeat); }
        void   setZoom (double newPixelsPerBeat, int anchorXInViewport);
        void   zoomBy (double factor);
        void   refreshAll();

    private:
        class Ruler;
        class Canvas;
        class Header;
        class HeaderColumn;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void syncHeaders();
        void updateCanvasSize();

        AudioEngine& engine;
        double pixelsPerBeat = 42.0;
        int    snapModeId    = 1; // 1=Auto, 2=Bar, 3=1/2, 4=1/4, 5=1/8, 6=1/16, 7=Off

        Track* selTrack = nullptr;
        std::shared_ptr<Clip> selClip;

        SyncViewport viewport;
        std::unique_ptr<Ruler> ruler;
        std::unique_ptr<Canvas> canvas;
        std::unique_ptr<HeaderColumn> headerColumn;

        juce::TextButton addAudioButton { "+Audio" }, addSynthButton { "+Synth" }, addDrumButton { "+Drums" },
                         zoomInButton { "+" }, zoomOutButton { "-" };
        juce::ComboBox   snapBox;

        int lastPlayheadX = -1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArrangementView)
    };
}
