# nux

**nux** is a Digital Audio Workstation for Windows, written in modern C++17 with the [JUCE](https://juce.com) framework.

```
 transport  |  ruler + loop region
 -----------+--------------------------------------------------------
 track      |  [ audio clip with waveform ]      [ MIDI clip ]
 headers    |
 (M S R)    |  scrolling, zoomable, snap-to-grid timeline
 -----------+--------------------------------------------------------
 Mixer  |  Piano Roll  |  Keyboard                      (bottom panel)
```

## Features

| Area | What works |
|------|-----------|
| Tracks | Unlimited audio tracks and instrument (MIDI) tracks, rename, delete, colour coded |
| Timeline | Zoom (Ctrl+wheel), snap grid, drag/move clips between tracks, resize, split (`S`), duplicate (`Ctrl+D`), delete, drag & drop audio files from Explorer |
| Transport | Play / stop / record, loop region (Ctrl+drag on the ruler), metronome with accent, tempo 20-300 BPM, bars:beats and time readout |
| Audio | Import WAV / AIFF / FLAC / OGG / MP3, waveform display, sample-accurate playback with fades, audio recording with input-latency compensation |
| MIDI | Piano roll (add, move, resize, velocity, delete), MIDI keyboard input, on-screen + computer keyboard, MIDI recording |
| Instruments | Built-in polyphonic synth (sine / saw / square / triangle, PolyBLEP anti-aliased) and **VST3 instrument hosting** |
| Effects | Per-track 3-band EQ, pan, volume, mute / solo, **VST3 insert effects**, stereo peak meters, master fader |
| Projects | Save / load `.nux` projects (including plugin state), export 24-bit WAV bounce |
| Devices | WASAPI / DirectSound (ASIO optional, see below), MIDI input selection, device settings dialog |

### Keyboard shortcuts

| Key | Action | Key | Action |
|-----|--------|-----|--------|
| `Space` | Play / stop | `Ctrl+S` | Save |
| `R` | Record | `Ctrl+O` | Open |
| `L` | Loop on/off | `Ctrl+N` | New |
| `C` | Metronome on/off | `Ctrl+I` | Import audio |
| `Home` | Return to start | `Ctrl+E` | Export WAV |
| `S` | Split clip at playhead | `Ctrl+D` | Duplicate clip |
| `Del` | Delete clip | `Ctrl+wheel` | Zoom |

## Building on Windows

### 1. One-time setup (installs Git, GitHub CLI, CMake, Ninja, VS 2022 Build Tools, VS Code)

```powershell
git clone https://github.com/KAVORANEWS/nux-daw.git
cd nux-daw
Set-ExecutionPolicy -Scope Process Bypass
.\scripts\setup-windows.ps1
```

Re-open PowerShell afterwards so the new tools are on `PATH`, then sign in to GitHub:

```powershell
gh auth login
```

### 2. Build and run

```powershell
.\scripts\build-windows.ps1 -Run
```

The first build downloads JUCE 8.0.6 automatically (CMake `FetchContent`). The result is
`build\nux_artefacts\Release\nux.exe`.

Prefer an IDE? Open the folder in **Visual Studio 2022** ("Open a local folder") or **VS Code** with the CMake Tools extension -
the `CMakeLists.txt` is all that is needed.

### Prebuilt binaries

Every push builds nux on GitHub Actions (`.github/workflows/build-windows.yml`) and uploads `nux-windows-x64.zip`
as an artifact. Push a tag such as `v0.1.0` to publish it as a GitHub Release.

## Project layout

```
Source/
  Main.cpp                    application + main window
  Common.h                    JUCE module includes
  Engine/
    AudioEngine.*             device callback, mixer, transport, recording, export, project I/O
    Track.*                   clips, synth / VST3 slot, EQ, per-track rendering
    Clip.h                    audio + MIDI clip data model
    NuxSynth.h                built-in synthesiser
  UI/
    MainComponent.*           menus, shortcuts, dialogs, layout
    TransportBar.*            transport controls, tempo, master
    ArrangementView.*         headers, ruler, timeline canvas
    MixerView.*               channel strips
    PianoRoll.*               MIDI note editor
    PluginWindow.h            VST3 editor windows
    NuxLookAndFeel.h          dark theme
```

### Threading model

* The audio thread never allocates or blocks on the UI: it `try-lock`s the engine mutex once per block and outputs silence
  for that single block if the message thread happens to be editing the project.
* Continuously changing parameters (volume, pan, EQ, mute, solo ...) are `std::atomic`s read directly by the audio thread.
* Audio recording streams to disk through a `ThreadedWriter`, so disk I/O never happens on the audio thread.

## Optional: ASIO

ASIO needs Steinberg's SDK, which cannot be redistributed. Download it, then in `CMakeLists.txt` change `JUCE_ASIO=0`
to `JUCE_ASIO=1` and add the SDK's `common` folder with `target_include_directories(nux PRIVATE <path-to-asio-sdk>/common)`.
WASAPI works out of the box and is fine for most interfaces.

## Roadmap

- Undo / redo
- Automation lanes (volume, pan, plugin parameters)
- Audio clip fades, gain and time-stretching
- Sends / buses / sidechain
- Plugin delay compensation
- MIDI CC and pitch-bend editing, quantise
- Track freezing and stems export

## Licensing

nux links against JUCE, which is dual licensed (AGPLv3 / commercial). If you distribute nux binaries you must comply with
one of JUCE's licenses - see <https://juce.com/legal/juce-8-licence/>.

---

### Quick start (Sinhala / Singlish)

1. PowerShell eke `git clone https://github.com/KAVORANEWS/nux-daw.git` karanna.
2. `.\scripts\setup-windows.ps1` run karanna - Git, GitHub CLI, CMake, Visual Studio Build Tools okkoma install wenawa.
3. PowerShell eka close karala aye open karala `gh auth login` karanna.
4. `.\scripts\build-windows.ps1 -Run` - nux build wela open wenawa.
5. Track ekak select karala `Space` thiyala play, `R` thiyala record.
