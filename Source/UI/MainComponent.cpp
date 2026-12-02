#include "MainComponent.h"
#include "PluginWindow.h"

namespace nux
{
    namespace
    {
        // Engine must be initialised before the child components are built, so we do it in a helper
        // that is evaluated inside the member-initialiser list.
        AudioEngine& initialised (AudioEngine& e)
        {
            e.onTrackWillBeRemoved = [] (Track* t) { PluginWindowManager::get().close (t); };
            e.onBeforeProjectClear = [] { PluginWindowManager::get().closeAll(); };
            e.initialise();
            return e;
        }
    }

    MainComponent::MainComponent()
        : menuBar (this),
          transport (initialised (engine)),
          arrangement (engine),
          mixer (engine),
          pianoRoll (engine),
          keyboardPanel (engine.keyboardState)
    {
        setWantsKeyboardFocus (true);

        addAndMakeVisible (menuBar);
        addAndMakeVisible (transport);
        addAndMakeVisible (arrangement);
        addAndMakeVisible (splitter);

        tabs.setTabBarDepth (30);
        tabs.addTab ("Mixer",      colours::background, &mixer, false);
        tabs.addTab ("Piano Roll", colours::background, &pianoRoll, false);
        tabs.addTab ("Keyboard",   colours::background, &keyboardPanel, false);
        tabs.setOutline (0);
        addAndMakeVisible (tabs);

        splitter.onDragToY = [this] (int y)
        {
            bottomHeight = getHeight() - y;
            resized();
        };

        transport.onError = [this] (const juce::String& msg) { showError ("Cannot record", msg); };

        arrangement.onSelectionChanged = [this]
        {
            auto c = arrangement.getSelectedClip();
            if (c != nullptr && c->type == Clip::Type::midi)
                pianoRoll.setClip (c);
        };

        arrangement.onOpenClip = [this] (std::shared_ptr<Clip> c)
        {
            pianoRoll.setClip (c);
            tabs.setCurrentTabIndex (1);
        };

        arrangement.onRequestImport = [this] (Track* t, double beat) { importAudio (t, beat); };
        mixer.onOpenPluginManager   = [this] { showPluginManager(); };

        addMouseListener (this, true);
        engine.addChangeListener (this);

        newProjectWithDemo();
        setSize (1360, 840);
    }

    MainComponent::~MainComponent()
    {
        engine.removeChangeListener (this);
        removeMouseListener (this);
        chooser.reset();

        PluginWindowManager::get().closeAll();
        engine.onTrackWillBeRemoved = nullptr;
        engine.onBeforeProjectClear = nullptr;
        engine.shutdown();
    }

    void MainComponent::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
    }

    void MainComponent::resized()
    {
        auto r = getLocalBounds();
        menuBar.setBounds (r.removeFromTop (24));
        transport.setBounds (r.removeFromTop (56));

        bottomHeight = juce::jlimit (160, juce::jmax (160, r.getHeight() - 180), bottomHeight);
        tabs.setBounds (r.removeFromBottom (bottomHeight));
        splitter.setBounds (r.removeFromBottom (6));
        arrangement.setBounds (r);
    }

    void MainComponent::mouseDown (const juce::MouseEvent& e)
    {
        // keep keyboard shortcuts alive, except while typing or playing the on-screen keyboard
        if (dynamic_cast<juce::TextEditor*> (e.originalComponent) == nullptr
            && dynamic_cast<juce::MidiKeyboardComponent*> (e.originalComponent) == nullptr)
            grabKeyboardFocus();
    }

    void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        updateTitle();
    }

    void MainComponent::updateTitle()
    {
        const auto name = engine.currentProjectFile.getFileNameWithoutExtension();

        if (auto* top = getTopLevelComponent())
            top->setName ("nux  -  " + (name.isEmpty() ? juce::String ("Untitled") : name));
    }

    // ----------------------------------------------------------------------------------------------
    //  Keyboard shortcuts
    // ----------------------------------------------------------------------------------------------
    bool MainComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto cmd = juce::ModifierKeys::commandModifier;

        if (key == juce::KeyPress (juce::KeyPress::spaceKey))                  { perform (transportPlay);   return true; }
        if (key == juce::KeyPress ('r'))                                       { perform (transportRecord); return true; }
        if (key == juce::KeyPress ('l'))                                       { perform (transportLoop);   return true; }
        if (key == juce::KeyPress ('c'))                                       { perform (transportClick);  return true; }
        if (key == juce::KeyPress (juce::KeyPress::homeKey))                   { perform (transportRewind); return true; }
        if (key == juce::KeyPress ('s'))                                       { perform (editSplit);       return true; }
        if (key == juce::KeyPress (juce::KeyPress::deleteKey)
            || key == juce::KeyPress (juce::KeyPress::backspaceKey))           { perform (editDeleteClip);  return true; }

        if (key == juce::KeyPress ('s', cmd, 0))                               { perform (fileSave);   return true; }
        if (key == juce::KeyPress ('o', cmd, 0))                               { perform (fileOpen);   return true; }
        if (key == juce::KeyPress ('n', cmd, 0))                               { perform (fileNew);    return true; }
        if (key == juce::KeyPress ('d', cmd, 0))                               { perform (editDuplicate); return true; }
        if (key == juce::KeyPress ('i', cmd, 0))                               { perform (fileImport); return true; }
        if (key == juce::KeyPress ('e', cmd, 0))                               { perform (fileExport); return true; }

        return false;
    }

    // ----------------------------------------------------------------------------------------------
    //  Menus
    // ----------------------------------------------------------------------------------------------
    juce::StringArray MainComponent::getMenuBarNames()
    {
        return { "File", "Edit", "Transport", "Options", "Help" };
    }

    juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
    {
        juce::PopupMenu m;

        switch (index)
        {
            case 0:
                m.addItem (fileNew,    "New Project            Ctrl+N");
                m.addItem (fileOpen,   "Open...                Ctrl+O");
                m.addItem (fileSave,   "Save                   Ctrl+S");
                m.addItem (fileSaveAs, "Save As...");
                m.addSeparator();
                m.addItem (fileImport, "Import Audio...        Ctrl+I");
                m.addItem (fileExport, "Export / Bounce WAV... Ctrl+E");
                m.addSeparator();
                m.addItem (fileQuit,   "Exit");
                break;

            case 1:
                m.addItem (editAddAudio,   "Add Audio Track");
                m.addItem (editAddSynth,   "Add Synth Track");
                m.addItem (editDeleteTrack, "Delete Selected Track", arrangement.getSelectedTrack() != nullptr);
                m.addSeparator();
                m.addItem (editSplit,      "Split Clip at Playhead   S",  arrangement.getSelectedClip() != nullptr);
                m.addItem (editDuplicate,  "Duplicate Clip           Ctrl+D", arrangement.getSelectedClip() != nullptr);
                m.addItem (editDeleteClip, "Delete Clip              Del", arrangement.getSelectedClip() != nullptr);
                break;

            case 2:
                m.addItem (transportPlay,   "Play / Stop       Space", true, engine.isPlaying());
                m.addItem (transportRecord, "Record            R",     true, engine.isRecording());
                m.addItem (transportRewind, "Return to Start   Home");
                m.addSeparator();
                m.addItem (transportLoop,   "Loop              L", true, engine.loopEnabled.load());
                m.addItem (transportClick,  "Metronome         C", true, engine.metronomeOn.load());
                break;

            case 3:
                m.addItem (optionsAudio,   "Audio / MIDI Settings...");
                m.addItem (optionsPlugins, "Plugin Manager (VST3)...");
                break;

            case 4:
                m.addItem (helpAbout, "About nux");
                break;

            default: break;
        }

        return m;
    }

    void MainComponent::menuItemSelected (int menuItemID, int)
    {
        perform (menuItemID);
    }

    void MainComponent::perform (int id)
    {
        switch (id)
        {
            case fileNew:        confirmDiscard ([this] { newProjectWithDemo(); }); break;
            case fileOpen:       confirmDiscard ([this] { openProject(); });        break;
            case fileSave:       saveProject (false);   break;
            case fileSaveAs:     saveProject (true);    break;
            case fileImport:     importAudio (arrangement.getSelectedTrack(), arrangement.snap (engine.getPositionBeats())); break;
            case fileExport:     exportWav();           break;
            case fileQuit:       juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;

            case editAddAudio:   if (auto* t = engine.addTrack (Track::Type::audio))      arrangement.select (t, nullptr); break;
            case editAddSynth:   if (auto* t = engine.addTrack (Track::Type::instrument)) arrangement.select (t, nullptr); break;
            case editDeleteTrack: arrangement.deleteSelectedTrack();            break;
            case editDeleteClip: arrangement.deleteSelectedClip();              break;
            case editDuplicate:  arrangement.duplicateSelectedClip();           break;
            case editSplit:      arrangement.splitSelectedClipAtPlayhead();     break;

            case transportPlay:   transport.togglePlay();   break;
            case transportRecord: transport.toggleRecord(); break;
            case transportRewind: engine.returnToStart();   break;
            case transportLoop:
            {
                const bool on = ! engine.loopEnabled.load();
                engine.loopEnabled = on;
                if (on && engine.loopEndBeat.load() <= engine.loopStartBeat.load())
                    engine.loopEndBeat = engine.loopStartBeat.load() + 4.0 * engine.beatsPerBar.load();
                arrangement.refreshAll();
                break;
            }
            case transportClick:  engine.metronomeOn = ! engine.metronomeOn.load(); break;

            case optionsAudio:    showAudioSettings(); break;
            case optionsPlugins:  showPluginManager(); break;

            case helpAbout:
                juce::AlertWindow::showMessageBoxAsync (
                    juce::MessageBoxIconType::InfoIcon, "About nux",
                    "nux  -  a Digital Audio Workstation for Windows\n"
                    "Built with JUCE and C++.\n\n"
                    "Audio + MIDI tracks, built-in synth, VST3 hosting, piano roll,\n"
                    "mixer with EQ, recording and WAV export.\n\n"
                    "Tips:\n"
                    "  Space = play/stop     R = record     L = loop     C = metronome\n"
                    "  Double-click a lane to create a MIDI clip / import audio\n"
                    "  Ctrl+drag on the ruler to set the loop region\n"
                    "  Ctrl+mouse wheel to zoom");
                break;

            default: break;
        }
    }

    // ----------------------------------------------------------------------------------------------
    //  Project actions
    // ----------------------------------------------------------------------------------------------
    void MainComponent::newProjectWithDemo()
    {
        pianoRoll.setClip (nullptr);
        arrangement.select (nullptr, nullptr);
        engine.newProject();

        // a tiny two-bar arpeggio so there is something to hear straight away
        if (! engine.tracks.empty())
        {
            if (auto clip = engine.addMidiClip (*engine.tracks[0], 0.0, 8.0))
            {
                const juce::ScopedLock sl (engine.lock);
                clip->name = "Arp";
                const int notes[] = { 60, 64, 67, 72, 67, 64, 62, 65, 69, 74, 69, 65 };
                double beat = 0.0;

                for (int n : notes)
                {
                    MidiNote note;
                    note.note = n;
                    note.startBeat = beat;
                    note.lengthBeats = 0.5;
                    note.velocity = 0.75f;
                    clip->notes.push_back (note);
                    beat += 0.5;
                }
            }

            arrangement.select (engine.tracks[0].get(), nullptr);
        }

        arrangement.refreshAll();
        updateTitle();
    }

    void MainComponent::confirmDiscard (std::function<void()> then)
    {
        bool hasContent = false;
        for (auto& t : engine.tracks)
            hasContent = hasContent || ! t->clips.empty();

        if (! hasContent)
        {
            then();
            return;
        }

        juce::Component::SafePointer<MainComponent> safe (this);

        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Unsaved changes")
                                          .withMessage ("Discard the current project?\n(Use File > Save first if you want to keep it.)")
                                          .withButton ("Discard")
                                          .withButton ("Cancel")
                                          .withAssociatedComponent (this),
                                      [safe, then] (int result)
                                      {
                                          if (safe != nullptr && result == 1)
                                              then();
                                      });
    }

    void MainComponent::openProject()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open nux project",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                       "*.nux");

        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            const auto file = fc.getResult();
            if (! file.existsAsFile())
                return;

            safe->pianoRoll.setClip (nullptr);
            safe->arrangement.select (nullptr, nullptr);

            const auto result = safe->engine.loadProject (file);
            safe->arrangement.refreshAll();
            safe->updateTitle();

            if (result.failed())
                safe->showError ("Open project", result.getErrorMessage());
        });
    }

    void MainComponent::saveProject (bool forceDialog)
    {
        if (! forceDialog && engine.currentProjectFile != juce::File())
        {
            if (! engine.saveProject (engine.currentProjectFile))
                showError ("Save project", "Could not write " + engine.currentProjectFile.getFullPathName());

            return;
        }

        auto start = engine.currentProjectFile != juce::File()
                         ? engine.currentProjectFile
                         : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("nux").getChildFile ("Untitled.nux");

        start.getParentDirectory().createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save nux project", start, "*.nux");

        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            auto file = fc.getResult();
            if (file == juce::File())
                return;

            file = file.withFileExtension ("nux");

            if (! safe->engine.saveProject (file))
                safe->showError ("Save project", "Could not write " + file.getFullPathName());

            safe->updateTitle();
        });
    }

    void MainComponent::importAudio (Track* target, double beat)
    {
        chooser = std::make_unique<juce::FileChooser> ("Import audio",
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       engine.formatManager.getWildcardForAllFormats());

        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [safe, target, beat] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            juce::StringArray paths;
            for (auto& f : fc.getResults())
                paths.add (f.getFullPathName());

            if (paths.isEmpty())
                return;

            // the track may have been deleted while the dialog was open
            Track* t = safe->engine.indexOfTrack (target) >= 0 ? target : nullptr;
            safe->arrangement.importFiles (paths, t, beat);
        });
    }

    void MainComponent::exportWav()
    {
        const double endBeat = engine.getProjectEndBeat();

        if (endBeat <= 0.0)
        {
            showError ("Export", "The project is empty - add some clips first.");
            return;
        }

        engine.stopTransport();

        chooser = std::make_unique<juce::FileChooser> ("Export WAV",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                           .getChildFile ("nux").getChildFile ("mixdown.wav"),
                                                       "*.wav");

        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            auto file = fc.getResult();
            if (file == juce::File())
                return;

            file = file.withFileExtension ("wav");
            file.getParentDirectory().createDirectory();

            auto& e = safe->engine;
            const double tail = 2.0 * e.bpm.load() / 60.0;   // two seconds for reverb / release tails
            juce::String error;

            {
                juce::MouseCursor::showWaitCursor();
                const bool ok = e.renderToFile (file, 0.0, e.getProjectEndBeat() + tail, error);
                juce::MouseCursor::hideWaitCursor();

                if (ok)
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export finished",
                                                            "Saved 24-bit WAV to:\n" + file.getFullPathName());
                else
                    safe->showError ("Export failed", error);
            }
        });
    }

    // ----------------------------------------------------------------------------------------------
    //  Dialogs
    // ----------------------------------------------------------------------------------------------
    void MainComponent::showAudioSettings()
    {
        auto* selector = new juce::AudioDeviceSelectorComponent (engine.deviceManager, 0, 2, 0, 2,
                                                                 true, false, true, false);
        selector->setSize (540, 480);

        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (selector);
        o.dialogTitle = "Audio / MIDI Settings";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    void MainComponent::showPluginManager()
    {
        auto* list = new juce::PluginListComponent (engine.pluginFormats, engine.knownPlugins,
                                                    engine.getDeadMansPedalFile(),
                                                    engine.props.getUserSettings(), true);
        list->setSize (760, 520);

        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (list);
        o.dialogTitle = "Plugin Manager - scan for VST3 plugins";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }

    void MainComponent::showError (const juce::String& title, const juce::String& message)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, message);
    }
}
