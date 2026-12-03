#include "Engine/SelfTest.h"
#include "UI/MainComponent.h"
#include "UI/NuxLookAndFeel.h"

class NuxApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "nux"; }
    const juce::String getApplicationVersion() override { return nux::kVersionString; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String& commandLine) override
    {
        auto args = juce::ArgumentList ("nux", commandLine);

        // Headless automated self-test mode (used by CTest & Windows GitHub Actions CI)
        if (args.containsOption ("--self-test"))
        {
            juce::File reportFile;
            for (int i = 0; i < args.size() - 1; ++i)
                if (args[i].text == "--self-test-report")
                    reportFile = juce::File::getCurrentWorkingDirectory().getChildFile (args[i + 1].text);

            const int code = nux::runEngineSelfTests (reportFile);
            setApplicationReturnValue (code);
            quit();
            return;
        }

        const bool screenshotMode = args.containsOption ("--screenshot");
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        mainWindow = std::make_unique<MainWindow> (getApplicationName(), ! screenshotMode);

        // Screenshot capture mode for automated visual QA & documentation
        if (screenshotMode)
        {
            juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("screenshots");
            for (int i = 0; i < args.size() - 1; ++i)
                if (args[i].text == "--screenshot")
                    outDir = juce::File::getCurrentWorkingDirectory().getChildFile (args[i + 1].text);

            outDir.createDirectory();
            captureScreenshotsAndQuit (outDir);
            return;
        }

        // Open a .nux project file if passed on the Windows command line / Explorer file association
        for (int i = 0; i < args.size(); ++i)
        {
            const auto tok = args[i].text.unquoted();
            if (tok.endsWithIgnoreCase (".nux"))
            {
                const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (tok);
                if (f.existsAsFile() && mainWindow != nullptr)
                    mainWindow->getMainComponent()->loadProjectFromPath (f);
                break;
            }
        }
    }

    void shutdown() override
    {
        mainWindow.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, bool openHardwareAudio)
            : DocumentWindow (name, nux::colours::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            mainComp = new nux::MainComponent (openHardwareAudio);
            setContentOwned (mainComp, true);
            setResizable (true, true);
            setResizeLimits (1060, 680, 4096, 2560);
            centreWithSize (1420, 880);
            setVisible (true);
        }

        nux::MainComponent* getMainComponent() const { return mainComp; }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        nux::MainComponent* mainComp = nullptr;
    };

private:
    void captureScreenshotsAndQuit (const juce::File& outDir)
    {
        juce::Timer::callAfterDelay (350, [this, outDir]
        {
            if (mainWindow == nullptr || mainWindow->getMainComponent() == nullptr)
            {
                quit();
                return;
            }

            auto* mc = mainWindow->getMainComponent();
            // Play briefly so meters & playhead look alive!
            mc->getEngine().setPositionBeats (9.5);
            mc->getEngine().masterPeakL.store (0.72f);
            mc->getEngine().masterPeakR.store (0.68f);
            for (size_t i = 0; i < mc->getEngine().tracks.size(); ++i)
            {
                const float lvl = 0.35f + 0.12f * (float) (i % 4);
                mc->getEngine().tracks[i]->peakL.store (lvl);
                mc->getEngine().tracks[i]->peakR.store (lvl * 0.92f);
            }
            if (mc->getEngine().tracks.size() >= 3)
                mc->getEngine().tracks[2]->showAutomation = true;
            mc->getArrangement().refreshAll();

            auto saveTab = [&] (int tabIdx, const char* filename)
            {
                mc->selectDockTab (tabIdx);
                mc->resized();
                mc->repaint();

                auto snap = mc->createComponentSnapshot (mc->getLocalBounds());
                juce::PNGImageFormat png;
                const auto file = outDir.getChildFile (filename);
                file.deleteFile();
                if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                    png.writeImageToStream (snap, *stream);
            };

            saveTab (0, "01_arrangement_mixer.png");

            // Select SuperSaw Chords for the Synth Rack screenshot so SuperSaw Unison & ADSR shine
            if (mc->getEngine().tracks.size() >= 3)
                mc->getArrangement().select (mc->getEngine().tracks[2].get(),
                                             mc->getEngine().tracks[2]->clips.empty() ? nullptr : mc->getEngine().tracks[2]->clips[0]);
            saveTab (1, "02_synth_drum_rack.png");

            // Select 808 Studio Drums for Step Sequencer
            if (! mc->getEngine().tracks.empty())
                mc->getArrangement().select (mc->getEngine().tracks[0].get(),
                                             mc->getEngine().tracks[0]->clips.empty() ? nullptr : mc->getEngine().tracks[0]->clips[0]);
            saveTab (2, "03_step_sequencer.png");

            // Select Horizon Arp clip for Piano Roll with F Minor scale highlighting
            if (mc->getEngine().tracks.size() >= 4 && ! mc->getEngine().tracks[3]->clips.empty())
                mc->getPianoRoll().setClip (mc->getEngine().tracks[3]->clips[0]);
            saveTab (3, "04_piano_roll.png");

            mainWindow.reset();
            quit();
        });
    }

    nux::NuxLookAndFeel lookAndFeel;
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (NuxApplication)
