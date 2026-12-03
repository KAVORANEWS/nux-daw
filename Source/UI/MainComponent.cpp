#include "MainComponent.h"
#include "PluginWindow.h"

namespace nux
{
    namespace
    {
        AudioEngine& initialised (AudioEngine& e, bool openHardwareAudio)
        {
            e.onTrackWillBeRemoved = [] (Track* t) { PluginWindowManager::get().closeForTrack (t); };
            e.onBeforeProjectClear = [] { PluginWindowManager::get().closeAll(); };
            e.initialise (openHardwareAudio);
            return e;
        }
    }

    MainComponent::MainComponent (bool openHardwareAudio)
        : menuBar (this),
          transport (initialised (engine, openHardwareAudio)),
          arrangement (engine),
          mixer (engine),
          synthEditor (engine),
          stepSequencer (engine),
          pianoRoll (engine),
          keyboardPanel (engine.keyboardState)
    {
        setWantsKeyboardFocus (true);

        addAndMakeVisible (menuBar);
        addAndMakeVisible (transport);
        addAndMakeVisible (arrangement);
        addAndMakeVisible (splitter);

        tabs.setTabBarDepth (30);
        tabs.addTab ("Mixer  (F1)",              colours::background, &mixer,         false);
        tabs.addTab ("Synth & Drum Rack  (F2)",  colours::background, &synthEditor,   false);
        tabs.addTab ("Step Sequencer  (F3)",     colours::background, &stepSequencer, false);
        tabs.addTab ("Piano Roll  (F4)",         colours::background, &pianoRoll,     false);
        tabs.addTab ("Keyboard & Keys  (F5)",    colours::background, &keyboardPanel, false);
        tabs.setOutline (0);
        addAndMakeVisible (tabs);

        splitter.onDragToY = [this] (int y)
        {
            bottomHeight = getHeight() - y;
            resized();
        };

        transport.onError = [this] (const juce::String& msg) { showError ("Cannot record", msg); };
        transport.onProjectMutated = [this]
        {
            arrangement.refreshAll();
            updateTitle();
        };

        arrangement.onSelectionChanged = [this]
        {
            auto* trk = arrangement.getSelectedTrack();
            synthEditor.setTargetTrack (trk);
            stepSequencer.setTargetTrack (trk);

            auto c = arrangement.getSelectedClip();
            if (c != nullptr && c->type == Clip::Type::midi)
                pianoRoll.setClip (c);
        };

        arrangement.onOpenClip = [this] (std::shared_ptr<Clip> c)
        {
            pianoRoll.setClip (c);
            tabs.setCurrentTabIndex (3);
        };

        stepSequencer.onClipCommitted = [this] (Track* t, std::shared_ptr<Clip> c)
        {
            arrangement.select (t, c);
            pianoRoll.setClip (c);
        };

        mixer.onSelectTrack = [this] (Track* t)
        {
            arrangement.select (t, nullptr);
        };

        arrangement.onRequestImport = [this] (Track* t, double beat) { importAudio (t, beat); };
        mixer.onOpenPluginManager   = [this] { showPluginManager(); };

        addMouseListener (this, true);
        engine.addChangeListener (this);

        loadDemoSong();
        setSize (1420, 880);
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

    void MainComponent::selectDockTab (int index)
    {
        tabs.setCurrentTabIndex (juce::jlimit (0, tabs.getNumTabs() - 1, index));
    }

    bool MainComponent::loadProjectFromPath (const juce::File& file)
    {
        if (! file.existsAsFile())
            return false;

        pianoRoll.setClip (nullptr);
        arrangement.select (nullptr, nullptr);
        const auto res = engine.loadProject (file);
        arrangement.refreshAll();
        updateTitle();
        return res.wasOk();
    }

    void MainComponent::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
    }

    void MainComponent::resized()
    {
        auto r = getLocalBounds();
        menuBar.setBounds (r.removeFromTop (24));
        transport.setBounds (r.removeFromTop (58));

        bottomHeight = juce::jlimit (215, juce::jmax (215, r.getHeight() - 190), bottomHeight);
        tabs.setBounds (r.removeFromBottom (bottomHeight));
        splitter.setBounds (r.removeFromBottom (5));
        arrangement.setBounds (r);
    }

    void MainComponent::mouseDown (const juce::MouseEvent& e)
    {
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
            top->setName ("nux v" + juce::String (kVersionString) + "  —  "
                          + (name.isEmpty() ? juce::String ("Neon Horizon (Demo)") : name));
    }

    // ----------------------------------------------------------------------------------------------
    //  Keyboard shortcuts
    // ----------------------------------------------------------------------------------------------
    bool MainComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto cmd   = juce::ModifierKeys::commandModifier;
        const auto shift = juce::ModifierKeys::shiftModifier;

        if (key == juce::KeyPress (juce::KeyPress::F1Key)) { selectDockTab (0); return true; }
        if (key == juce::KeyPress (juce::KeyPress::F2Key)) { selectDockTab (1); return true; }
        if (key == juce::KeyPress (juce::KeyPress::F3Key)) { selectDockTab (2); return true; }
        if (key == juce::KeyPress (juce::KeyPress::F4Key)) { selectDockTab (3); return true; }
        if (key == juce::KeyPress (juce::KeyPress::F5Key)) { selectDockTab (4); return true; }

        if (key == juce::KeyPress ('z', cmd, 0))         { perform (editUndo);        return true; }
        if (key == juce::KeyPress ('y', cmd, 0)
            || key == juce::KeyPress ('z', cmd | shift, 0)) { perform (editRedo);     return true; }

        if (key == juce::KeyPress (juce::KeyPress::spaceKey))        { perform (transportPlay);   return true; }
        if (key == juce::KeyPress ('r'))                             { perform (transportRecord); return true; }
        if (key == juce::KeyPress ('l'))                             { perform (transportLoop);   return true; }
        if (key == juce::KeyPress ('c'))                             { perform (transportClick);  return true; }
        if (key == juce::KeyPress (juce::KeyPress::homeKey))         { perform (transportRewind); return true; }
        if (key == juce::KeyPress ('s'))                             { perform (editSplit);       return true; }
        if (key == juce::KeyPress ('q'))                             { perform (editQuantize);    return true; }
        if (key == juce::KeyPress ('m'))                             { perform (editAddMarker);   return true; }
        if (key == juce::KeyPress ('m', shift, 0))                   { perform (editMuteClip);    return true; }
        if (key == juce::KeyPress (juce::KeyPress::deleteKey)
            || key == juce::KeyPress (juce::KeyPress::backspaceKey)) { perform (editDeleteClip);  return true; }

        if (key == juce::KeyPress ('s', cmd, 0))                     { perform (fileSave);        return true; }
        if (key == juce::KeyPress ('s', cmd | shift, 0))             { perform (fileSaveAs);      return true; }
        if (key == juce::KeyPress ('o', cmd, 0))                     { perform (fileOpen);        return true; }
        if (key == juce::KeyPress ('n', cmd, 0))                     { perform (fileNewEmpty);    return true; }
        if (key == juce::KeyPress ('d', cmd, 0))                     { perform (editDuplicate);   return true; }
        if (key == juce::KeyPress ('i', cmd, 0))                     { perform (fileImport);      return true; }
        if (key == juce::KeyPress ('e', cmd, 0))                     { perform (fileExportWav24); return true; }
        if (key == juce::KeyPress ('e', cmd | shift, 0))             { perform (fileExportStems); return true; }

        return false;
    }

    // ----------------------------------------------------------------------------------------------
    //  Menus
    // ----------------------------------------------------------------------------------------------
    juce::StringArray MainComponent::getMenuBarNames()
    {
        return { "File", "Edit", "Transport", "View", "Options", "Help" };
    }

    juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
    {
        juce::PopupMenu m;

        switch (index)
        {
            case 0: // File
                m.addItem (fileNewEmpty,    "New Empty Project           Ctrl+N");
                m.addItem (fileLoadDemo,    "Load Demo Song ('Neon Horizon')");
                m.addSeparator();
                m.addItem (fileOpen,        "Open Project...             Ctrl+O");
                m.addItem (fileSave,        "Save Project                Ctrl+S");
                m.addItem (fileSaveAs,      "Save Project As...          Ctrl+Shift+S");
                m.addSeparator();
                m.addItem (fileImport,      "Import Audio File...        Ctrl+I");
                m.addSeparator();
                m.addItem (fileExportWav24, "Export Mixdown (24-bit WAV)... Ctrl+E");
                m.addItem (fileExportFlac,  "Export Mixdown (24-bit FLAC)...");
                m.addItem (fileExportOgg,   "Export Mixdown (OGG Vorbis)...");
                m.addItem (fileExportLoop,  "Export Loop Region (WAV)...");
                m.addItem (fileExportStems, "Export Individual Track Stems... Ctrl+Shift+E");
                m.addSeparator();
                m.addItem (fileQuit,        "Exit");
                break;

            case 1: // Edit
            {
                const juce::String uTxt = engine.canUndo() ? ("Undo " + engine.getUndoDescription()) : "Undo";
                const juce::String rTxt = engine.canRedo() ? ("Redo " + engine.getRedoDescription()) : "Redo";
                m.addItem (editUndo, uTxt + "   Ctrl+Z", engine.canUndo());
                m.addItem (editRedo, rTxt + "   Ctrl+Y", engine.canRedo());
                m.addSeparator();
                m.addItem (editAddAudio,    "Add Audio Track");
                m.addItem (editAddSynth,    "Add Poly Synth Track");
                m.addItem (editAddDrums,    "Add 808 Studio Drum Track");
                m.addItem (editDeleteTrack, "Delete Selected Track", arrangement.getSelectedTrack() != nullptr);
                m.addSeparator();
                m.addItem (editSplit,       "Split Clip at Playhead      S",      arrangement.getSelectedClip() != nullptr);
                m.addItem (editDuplicate,   "Duplicate Clip              Ctrl+D", arrangement.getSelectedClip() != nullptr);
                m.addItem (editMuteClip,    "Mute / Unmute Clip          Shift+M",arrangement.getSelectedClip() != nullptr);
                m.addItem (editDeleteClip,  "Delete Clip                 Del",    arrangement.getSelectedClip() != nullptr);
                m.addSeparator();
                m.addItem (editQuantize,    "Quantize Piano Roll Notes   Q",      pianoRoll.getClip() != nullptr);
                m.addItem (editAddMarker,   "Add Marker at Playhead...   M");
                break;
            }

            case 2: // Transport
                m.addItem (transportPlay,    "Play / Stop             Space", true, engine.isPlaying());
                m.addItem (transportRecord,  "Record                  R",     true, engine.isRecording());
                m.addItem (transportRewind,  "Return to Start         Home");
                m.addSeparator();
                m.addItem (transportLoop,    "Loop Enabled            L", true, engine.loopEnabled.load());
                m.addItem (transportClick,   "Metronome Click         C", true, engine.metronomeOn.load());
                m.addItem (transportCountIn, "1-Bar Record Count-In",     true, engine.countInEnabled.load());
                m.addSeparator();
                m.addItem (transportPanic,   "All Notes Off / Panic");
                break;

            case 3: // View
                m.addItem (viewTabMixer, "Mixer                   F1", true, tabs.getCurrentTabIndex() == 0);
                m.addItem (viewTabSynth, "Synth & Drum Rack       F2", true, tabs.getCurrentTabIndex() == 1);
                m.addItem (viewTabSteps, "Step Sequencer          F3", true, tabs.getCurrentTabIndex() == 2);
                m.addItem (viewTabPiano, "Piano Roll              F4", true, tabs.getCurrentTabIndex() == 3);
                m.addItem (viewTabKeys,  "On-Screen Keyboard      F5", true, tabs.getCurrentTabIndex() == 4);
                break;

            case 4: // Options
                m.addItem (optionsAudio,   "Audio / MIDI Device Settings...");
                m.addItem (optionsPlugins, "Plugin Manager (Scan VST3)...");
                break;

            case 5: // Help
                m.addItem (helpAbout, "About nux v" + juce::String (kVersionString));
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
            case fileNewEmpty:    confirmDiscard ([this] { newEmptyProject(); }); break;
            case fileLoadDemo:    confirmDiscard ([this] { loadDemoSong(); });    break;
            case fileOpen:        confirmDiscard ([this] { openProject(); });     break;
            case fileSave:        saveProject (false);   break;
            case fileSaveAs:      saveProject (true);    break;
            case fileImport:      importAudio (arrangement.getSelectedTrack(), arrangement.snap (engine.getPositionBeats())); break;
            case fileExportWav24: exportMixdown (AudioEngine::ExportFormat::wav24,  false); break;
            case fileExportFlac:  exportMixdown (AudioEngine::ExportFormat::flac24, false); break;
            case fileExportOgg:   exportMixdown (AudioEngine::ExportFormat::ogg,    false); break;
            case fileExportLoop:  exportMixdown (AudioEngine::ExportFormat::wav24,  true);  break;
            case fileExportStems: exportTrackStems();    break;
            case fileQuit:        juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;

            case editUndo:
                if (engine.undo()) { arrangement.refreshAll(); updateTitle(); }
                break;
            case editRedo:
                if (engine.redo()) { arrangement.refreshAll(); updateTitle(); }
                break;

            case editAddAudio:
                engine.pushUndoState ("Add Audio Track");
                if (auto* t = engine.addTrack (Track::Type::audio)) arrangement.select (t, nullptr);
                break;
            case editAddSynth:
                engine.pushUndoState ("Add Synth Track");
                if (auto* t = engine.addTrack (Track::Type::instrument)) arrangement.select (t, nullptr);
                break;
            case editAddDrums:
                engine.pushUndoState ("Add Drum Track");
                if (auto* t = engine.addDrumTrack()) arrangement.select (t, nullptr);
                break;

            case editDeleteTrack: arrangement.deleteSelectedTrack();        break;
            case editDeleteClip:  arrangement.deleteSelectedClip();         break;
            case editDuplicate:   arrangement.duplicateSelectedClip();      break;
            case editSplit:       arrangement.splitSelectedClipAtPlayhead();break;
            case editMuteClip:    arrangement.toggleMuteSelectedClip();     break;
            case editQuantize:    pianoRoll.quantizeNotes();                break;
            case editAddMarker:   arrangement.promptAddMarkerAt (arrangement.snap (engine.getPositionBeats())); break;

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
            case transportClick:   engine.metronomeOn = ! engine.metronomeOn.load();       break;
            case transportCountIn: engine.countInEnabled = ! engine.countInEnabled.load(); break;
            case transportPanic:   engine.panicAllNotesOff();                              break;

            case viewTabMixer: selectDockTab (0); break;
            case viewTabSynth: selectDockTab (1); break;
            case viewTabSteps: selectDockTab (2); break;
            case viewTabPiano: selectDockTab (3); break;
            case viewTabKeys:  selectDockTab (4); break;

            case optionsAudio:   showAudioSettings(); break;
            case optionsPlugins: showPluginManager(); break;

            case helpAbout:
                juce::AlertWindow::showMessageBoxAsync (
                    juce::MessageBoxIconType::InfoIcon, "About nux v" + juce::String (kVersionString),
                    "nux  —  Studio Digital Audio Workstation for Windows\n"
                    "Built with JUCE 8 and modern C++17.\n\n"
                    "• Unlimited Audio, Poly Synth & 808 Studio Drum Tracks\n"
                    "• SuperSaw / FM / Subtractive Synth + Resonant SVF + 8 Presets\n"
                    "• 16/32-Step Beat Sequencer with Swing & Groove Presets\n"
                    "• Pro Piano Roll with Velocity Lane, Scale Highlighting & Quantize\n"
                    "• Per-Track 3-Band EQ, Drive, Compressor, Ping-Pong Delay & Reverb\n"
                    "• Separate VST3 Instrument & VST3 Insert Effect Slots per Track\n"
                    "• Volume Automation Curves, Section Markers & 64-Step Undo/Redo\n"
                    "• 24-bit WAV / FLAC / OGG Mixdown + Individual Track Stems Export");
                break;

            default: break;
        }
    }

    // ----------------------------------------------------------------------------------------------
    //  Project actions
    // ----------------------------------------------------------------------------------------------
    void MainComponent::newEmptyProject()
    {
        pianoRoll.setClip (nullptr);
        arrangement.select (nullptr, nullptr);
        engine.newProject();
        if (! engine.tracks.empty())
            arrangement.select (engine.tracks[0].get(), nullptr);
        arrangement.refreshAll();
        updateTitle();
    }

    void MainComponent::loadDemoSong()
    {
        pianoRoll.setClip (nullptr);
        arrangement.select (nullptr, nullptr);
        engine.loadDemoProject();

        if (engine.tracks.size() >= 4 && ! engine.tracks[3]->clips.empty())
            pianoRoll.setClip (engine.tracks[3]->clips[0]);

        if (! engine.tracks.empty())
            arrangement.select (engine.tracks[0].get(),
                                engine.tracks[0]->clips.empty() ? nullptr : engine.tracks[0]->clips[0]);

        arrangement.refreshAll();
        updateTitle();
    }

    void MainComponent::confirmDiscard (std::function<void()> then)
    {
        if (! engine.canUndo())
        {
            then();
            return;
        }

        juce::Component::SafePointer<MainComponent> safe (this);

        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Unsaved changes")
                                          .withMessage ("Discard unsaved edits to the current project?\n(Use File > Save first if you want to keep them.)")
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
            else
                updateTitle();
            return;
        }

        auto start = engine.currentProjectFile != juce::File()
                         ? engine.currentProjectFile
                         : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                               .getChildFile ("nux").getChildFile ("Untitled.nux");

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

            Track* t = safe->engine.indexOfTrack (target) >= 0 ? target : nullptr;
            safe->arrangement.importFiles (paths, t, beat);
        });
    }

    void MainComponent::exportMixdown (AudioEngine::ExportFormat fmt, bool loopOnly)
    {
        const double startBeat = loopOnly ? engine.loopStartBeat.load() : 0.0;
        const double rawEnd    = loopOnly ? engine.loopEndBeat.load()   : engine.getProjectEndBeat();

        if (rawEnd <= startBeat)
        {
            showError ("Export", "Nothing to export - add some clips or set a valid loop range first.");
            return;
        }

        engine.stopTransport();

        const juce::String ext = AudioEngine::extensionForFormat (fmt);
        chooser = std::make_unique<juce::FileChooser> ("Export Mixdown",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                           .getChildFile ("nux").getChildFile ("mixdown." + ext),
                                                       "*." + ext);

        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe, fmt, ext, startBeat, rawEnd, loopOnly] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            auto file = fc.getResult();
            if (file == juce::File())
                return;

            file = file.withFileExtension (ext);
            file.getParentDirectory().createDirectory();

            auto& e = safe->engine;
            const double tail = loopOnly ? 0.0 : (2.0 * e.bpm.load() / 60.0);
            juce::String error;

            juce::MouseCursor::showWaitCursor();
            const bool ok = e.renderToFile (file, startBeat, rawEnd + tail, fmt, error);
            juce::MouseCursor::hideWaitCursor();

            if (ok)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export finished",
                                                        "Saved mixdown to:\n" + file.getFullPathName());
            else
                safe->showError ("Export failed", error);
        });
    }

    void MainComponent::exportTrackStems()
    {
        const double endBeat = engine.getProjectEndBeat();
        if (endBeat <= 0.0)
        {
            showError ("Export Stems", "The project has no clips to export.");
            return;
        }

        engine.stopTransport();

        auto defaultDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                              .getChildFile ("nux").getChildFile ("Stems");
        defaultDir.createDirectory();

        chooser = std::make_unique<juce::FileChooser> ("Select Folder for Track Stems", defaultDir);
        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            const auto folder = fc.getResult();
            if (folder == juce::File())
                return;

            auto& e = safe->engine;
            const double tail = 2.0 * e.bpm.load() / 60.0;
            int count = 0;
            juce::String err;

            juce::MouseCursor::showWaitCursor();
            const bool ok = e.exportStems (folder, 0.0, e.getProjectEndBeat() + tail,
                                           AudioEngine::ExportFormat::wav24, count, err);
            juce::MouseCursor::hideWaitCursor();

            if (ok)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Stems Exported",
                                                        "Exported " + juce::String (count) + " stereo 24-bit WAV stems to:\n"
                                                            + folder.getFullPathName());
            else
                safe->showError ("Export Stems Failed", err);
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
        o.dialogTitle = "Audio / MIDI Device Settings";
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
        o.dialogTitle = "Plugin Manager — Scan & Manage VST3 Plugins";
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
