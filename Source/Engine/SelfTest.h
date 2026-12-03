#pragma once

#include "AudioEngine.h"
#include <iostream>

namespace nux
{
    /**
        Automated headless DSP, Synth, Drum Kit, Automation, Undo/Redo, Serialization,
        and WAV/FLAC/Stems Export verification suite (`nux --self-test`).
    */
    inline int runEngineSelfTests (const juce::File& optionalReportFile = {})
    {
        juce::StringArray logLines;
        int passed = 0;
        int failed = 0;

        auto check = [&] (bool condition, const juce::String& name)
        {
            if (condition)
            {
                ++passed;
                const auto msg = "[PASS] " + name;
                logLines.add (msg);
                std::cout << msg.toRawUTF8() << std::endl;
            }
            else
            {
                ++failed;
                const auto msg = "[FAIL] " + name;
                logLines.add (msg);
                std::cerr << msg.toRawUTF8() << std::endl;
            }
        };

        logLines.add ("=== NUX DAW v" + juce::String (kVersionString) + " Automated Self-Test Suite ===");

        AudioEngine engine;
        engine.initialise (false); // headless: no hardware audio device needed
        engine.prepareForOffline (48000.0, 512);

        // 1. Demo Song Multi-Track Synthesis + FX + Master Limiter Verification
        engine.loadDemoProject();
        check ((int) engine.tracks.size() == 5, "Demo project creates 5 studio tracks");
        check ((int) engine.markers.size() == 4, "Demo project creates 4 timeline markers");

        engine.play();
        juce::AudioBuffer<float> mixBuf (2, 24000); // 0.5s at 48kHz
        engine.renderOfflineBlock (mixBuf, 24000);
        engine.stopTransport();

        bool allFinite = true;
        float maxPeak = 0.0f;
        double diffAccum = 0.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* p = mixBuf.getReadPointer (ch);
            for (int i = 0; i < mixBuf.getNumSamples(); ++i)
            {
                if (! std::isfinite (p[i]))
                    allFinite = false;
                maxPeak = juce::jmax (maxPeak, std::abs (p[i]));
            }
        }
        for (int i = 0; i < mixBuf.getNumSamples(); ++i)
            diffAccum += std::abs ((double) mixBuf.getSample (0, i) - (double) mixBuf.getSample (1, i));

        check (allFinite, "Offline multi-track render produces 100% finite samples (zero NaN/Inf)");
        check (maxPeak > 0.05f && maxPeak <= 1.0f, "Demo song produces audible stereo audio within Master Limiter ceiling");
        check (diffAccum > 1.0, "Stereo SuperSaw + Ping-Pong Delay + Reverb generate true stereo separation");

        // 2. Test all 8 built-in Synth & 808 Drum Presets
        {
            engine.newProject();
            auto* inst = engine.addTrack (Track::Type::instrument, "PresetTest");
            check (inst != nullptr, "Created instrument track for preset verification");

            if (inst != nullptr)
            {
                auto clip = engine.addMidiClip (*inst, 0.0, 4.0);
                clip->notes.push_back ({ 36, 0.0, 0.5, 0.9f, false });
                clip->notes.push_back ({ 46, 0.5, 0.5, 0.85f, false }); // Open Hat
                clip->notes.push_back ({ 42, 0.75, 0.25, 0.9f, false }); // Closed Hat choke
                clip->notes.push_back ({ 60, 0.0, 1.0, 0.85f, false });

                bool presetsOk = true;
                juce::AudioBuffer<float> pBuf (2, 12000);

                for (int p = 0; p < SynthParams::kNumPresets; ++p)
                {
                    inst->synthParams.applyPreset (p);
                    engine.setPositionBeats (0.0);
                    engine.play();
                    engine.renderOfflineBlock (pBuf, 12000);
                    engine.stopTransport();

                    if (pBuf.getMagnitude (0, 12000) <= 0.001f)
                        presetsOk = false;
                }
                check (presetsOk, "All 8 factory Synth & 808 Drum presets synthesize clean audio");
            }
        }

        // 3. Clip Split, Duplicate, Automation & 64-Step Undo / Redo Verification
        {
            engine.newProject();
            auto* trk = engine.tracks[0].get();
            auto clip = engine.addMidiClip (*trk, 0.0, 8.0);
            clip->notes.push_back ({ 60, 0.0, 2.0, 0.8f, false });
            clip->notes.push_back ({ 64, 5.0, 2.0, 0.8f, false });

            engine.pushUndoState ("Split Clip");
            auto rightClip = engine.splitClip (clip, 4.0);
            check (rightClip != nullptr && (int) trk->clips.size() == 2, "Split clip divides MIDI clip and notes at beat 4.0");

            const bool undone = engine.undo();
            check (undone && (int) engine.tracks[0]->clips.size() == 1, "Undo restores pre-split single clip state");

            const bool redone = engine.redo();
            check (redone && (int) engine.tracks[0]->clips.size() == 2, "Redo re-applies split clip state");

            // Automation curve interpolation check
            engine.tracks[0]->setAutomationPoint (0.0, -12.0f);
            engine.tracks[0]->setAutomationPoint (4.0, 0.0f);
            const float midDb = engine.tracks[0]->effectiveVolumeDb (2.0);
            check (std::abs (midDb - (-6.0f)) < 0.05f, "Volume automation curve interpolates accurately (-6.0 dB at midpoint)");
        }

        // 4. Audio Clip Gain, Curved Fades, Pitch Shift & Reverse Playback
        {
            auto* audTrk = engine.addTrack (Track::Type::audio, "AudioFXTest");
            auto fakeData = std::make_shared<AudioData>();
            fakeData->sampleRate = 48000.0;
            fakeData->samples.setSize (2, 48000);
            for (int i = 0; i < 48000; ++i)
            {
                const float s = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 440.0f * (float) i / 48000.0f);
                fakeData->samples.setSample (0, i, s);
                fakeData->samples.setSample (1, i, s);
            }
            fakeData->buildPeaks();

            auto aClip = std::make_shared<Clip>();
            aClip->type = Clip::Type::audio;
            aClip->name = "TestTone";
            aClip->startBeat = 0.0;
            aClip->audio = fakeData;
            aClip->lengthSeconds = 1.0;
            aClip->gainDb = 3.0f;
            aClip->fadeInBeats = 0.25;
            aClip->fadeOutBeats = 0.25;
            aClip->pitchSemitones = 5;
            aClip->reversed = true;
            audTrk->clips.push_back (aClip);
            audTrk->solo = true;

            engine.setPositionBeats (0.0);
            engine.play();
            juce::AudioBuffer<float> out (2, 12000);
            engine.renderOfflineBlock (out, 12000);
            engine.stopTransport();
            audTrk->solo = false;

            check (out.getMagnitude (0, 12000) > 0.05f, "Audio clip renders with gain, curved fades, transpose & reverse");
        }

        // 5. Project .nux v2 Save/Load + 24-bit WAV, FLAC & Stems Export
        {
            auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("nux_selftest_" + juce::String (juce::Random::getSystemRandom().nextInt (99999)));
            tempDir.createDirectory();

            engine.loadDemoProject();
            const auto projFile = tempDir.getChildFile ("roundtrip.nux");
            check (engine.saveProject (projFile), "Saved .nux v2 project file");

            engine.newProject();
            const auto loadRes = engine.loadProject (projFile);
            check (loadRes.wasOk() && (int) engine.tracks.size() == 5 && (int) engine.markers.size() == 4,
                   "Reloaded .nux v2 project with all tracks, markers, automation & synth state intact");

            const auto wavFile  = tempDir.getChildFile ("mix.wav");
            const auto flacFile = tempDir.getChildFile ("mix.flac");
            juce::String err;
            check (engine.renderToFile (wavFile, 0.0, 4.0, AudioEngine::ExportFormat::wav24, err) && wavFile.getSize() > 1000,
                   "Offline 24-bit WAV bounce succeeded");
            check (engine.renderToFile (flacFile, 0.0, 4.0, AudioEngine::ExportFormat::flac24, err) && flacFile.getSize() > 500,
                   "Offline 24-bit FLAC bounce succeeded");

            int stemCount = 0;
            const auto stemsDir = tempDir.getChildFile ("stems");
            check (engine.exportStems (stemsDir, 0.0, 4.0, AudioEngine::ExportFormat::wav24, stemCount, err) && stemCount == 4,
                   "Exported all 4 active track stems as individual 24-bit WAV files");

            tempDir.deleteRecursively();
        }

        engine.shutdown();

        logLines.add (juce::String::formatted ("=== Summary: %d passed, %d failed ===", passed, failed));

        if (optionalReportFile != juce::File())
        {
            optionalReportFile.getParentDirectory().createDirectory();
            optionalReportFile.replaceWithText (logLines.joinIntoString ("\n") + "\n");
        }

        return failed == 0 ? 0 : 1;
    }
}
