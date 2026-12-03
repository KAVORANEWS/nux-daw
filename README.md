<p align="center">
  <img src="Assets/icon.png" alt="nux DAW icon" width="112" height="112" />
</p>

<h1 align="center">nux — Studio Digital Audio Workstation</h1>

<p align="center">
  <strong>Modern Windows x64 Digital Audio Workstation built with C++17 &amp; JUCE 8</strong><br/>
  Multi-Track Arrangement • Polyphonic SuperSaw/FM Synth • 808/909 Drum Rack &amp; Step Sequencer • Studio Mixer &amp; FX • VST3 Hosting
</p>

<p align="center">
  <a href="https://github.com/KAVORANEWS/nux-daw/actions/workflows/build-windows.yml">
    <img src="https://github.com/KAVORANEWS/nux-daw/actions/workflows/build-windows.yml/badge.svg" alt="Build nux (Windows x64)" />
  </a>
  <a href="https://github.com/KAVORANEWS/nux-daw/releases">
    <img src="https://img.shields.io/github/v/release/KAVORANEWS/nux-daw?label=Windows%20x64%20Release&color=7c5cff" alt="Latest Release" />
  </a>
</p>

---

## Studio Screenshots

### 1. Multi-Track Arrangement, Timeline Markers, Automation & Mixing Console (`F1`)
![Arrangement & Mixer](docs/screenshots/01_arrangement_mixer.png)

### 2. Polyphonic SuperSaw / FM Synthesizer, Cytomic SVF Filter, ADSR & Live Pads (`F2`)
![Synth & Drum Rack](docs/screenshots/02_synth_drum_rack.png)

### 3. 16 / 32-Step 808 Drum Sequencer with Swing & Groove Presets (`F3`)
![Step Sequencer](docs/screenshots/03_step_sequencer.png)

### 4. MIDI Piano Roll with Scale Highlighting, Quantize, Transpose & Velocity Lane (`F4`)
![Piano Roll](docs/screenshots/04_piano_roll.png)

---

## Complete Feature Matrix (v1.0.0)

| Module | Capabilities |
|--------|--------------|
| **Arrangement & Timeline** | Unlimited Audio, Poly Synth & 808 Drum tracks; 12-colour studio palette; section **Markers** (`INTRO`, `GROOVE`, `DROP`, `OUTRO` — `Shift+M`); loop range (`Ctrl+Drag` on ruler); adaptive snap grid (`Auto`, `Bar`, `1/2`, `1/4`, `1/8`, `1/16`, `Off`); `Ctrl+Wheel` zoom; drag-and-drop audio import from Windows Explorer |
| **Non-Destructive Clips** | Audio & MIDI clips with move across tracks, right-edge resize/loop, curved **S-curve Fade-In / Fade-Out** handles, clip gain (`-24 dB` to `+12 dB`), **pitch shift** (`-24` to `+24` semitones), **reverse audio**, clip mute (`M`), split at playhead (`S`), duplicate (`Ctrl+D`) |
| **Volume Automation** | Per-track automation lane toggle (`A` button on track header), double-click to insert/remove breakpoints, drag nodes from `-36 dB` to `+6 dB`, real-time linear dB interpolation |
| **Built-in Poly Synth** | 12-voice polyphonic engine: **SuperSaw** (5x stereo unison detune), **Saw**, **Square/Pulse**, **Triangle**, **Sine**, **2-Op FM** + **Sub Oscillator** (`-1 oct`) + **White Noise**; zero-delay feedback **Cytomic TPT State-Variable Filter** (`LP`, `BP`, `HP`) with resonance & envelope modulation; Amp & Filter ADSR; 8 factory presets + live chord/note trigger pads |
| **808 / 909 Drum Rack** | Dedicated synthesized 8-piece drum kit (**Kick 808**, **Snare**, **Clap**, **Closed Hat**, **Open Hat** with authentic hi-hat choke group, **Low Tom**, **Rim Perc**, **Crash**) |
| **Step Sequencer** | 8-row × **16 / 32-step** drum sequencer with normal / accent / ghost velocity states (`Shift+Click`), **Swing** (`0%–75%`), 4 built-in groove presets (*Four-on-the-Floor*, *808 Trap Bounce*, *Boom-Bap Classic*, *Breakbeat Sync*), live pattern playback, and one-click **Write to Timeline** |
| **Piano Roll Editor** | Draw, move, resize & delete MIDI notes; **Scale Highlighting & Scale Lock** (*Chromatic, Major, Natural Minor, Harmonic Minor, Pentatonic, Dorian, Blues*); **Quantize** (`Q`), `-1/+1` semitone & `-12/+12` octave transpose; interactive **Velocity Stalks Lane** |
| **Studio Mixer & FX** | Per-track **3-Band EQ** (Low Shelf, Mid Peak, High Shelf), **Soft-Clip Drive**, **RMS Compressor**, **Tempo-Synced Ping-Pong Stereo Delay**, **Stereo Algorithmic Reverb**, Pan, Fader, Mute/Solo/Arm, Peak-Hold Stereo Meters, and **Master Bus Soft-Knee Brickwall Limiter** (`-0.3 dBFS` ceiling) |
| **VST3 Plugin Hosting** | Dual VST3 slots per track (**VST3 Instrument** + **VST3 Insert FX**), recursive scanner (`C:\Program Files\Common Files\VST3`), floating native plugin GUI windows, full VST3 binary state save/restore |
| **Undo / Redo & I/O** | **64-step Undo/Redo** (`Ctrl+Z` / `Ctrl+Y`) preserving clips, notes, automation & audio pool; `.nux` v2 project files with embedded relative audio references; **Demo Song** (*"Neon Horizon"* at 124 BPM); offline bounce to **WAV (16-bit / 24-bit / 32-bit float)**, **FLAC**, **OGG Vorbis**, and **Individual Track Stems Export** |
| **Audio & MIDI Hardware** | Windows **WASAPI** (shared & low-latency) and **DirectSound** out of the box, optional **Steinberg ASIO**, all hardware MIDI inputs + QWERTY musical typing (`A W S E D F T G Y H U J K`) + **MIDI Panic** (`PANIC`) |

---

## Keyboard Shortcuts

| Shortcut | Action | Shortcut | Action |
|----------|--------|----------|--------|
| `Space` | Play / Stop | `Ctrl + Z` / `Ctrl + Y` | Undo / Redo |
| `R` | Record Arm / Record | `Ctrl + N` / `O` / `S` | New / Open / Save `.nux` |
| `L` | Toggle Loop | `Ctrl + Shift + S` | Save Project As |
| `C` | Toggle Metronome Click | `Ctrl + I` | Import Audio File(s) |
| `Home` | Return Playhead to Start | `Ctrl + E` | Export Mixdown (WAV / FLAC / OGG) |
| `Shift + M` | Add Timeline Marker | `Ctrl + Shift + E` | Export All Track Stems (24-bit WAV) |
| `S` | Split Selected Clip at Playhead | `Ctrl + T` | Add Synth Track |
| `Ctrl + D` | Duplicate Selected Clip | `Ctrl + Shift + T` | Add Audio Track |
| `M` | Mute / Unmute Selected Clip | `Ctrl + Shift + D` | Add 808 Drum Track |
| `Delete` | Delete Selected Clip / Notes | `F1` – `F5` | Switch Bottom Studio Dock Tabs |
| `Ctrl + Wheel` | Horizontal Timeline / Piano Roll Zoom | `A W S E D F ...` | Play Musical Typing Keyboard |

---

## Quick Start on Windows

### Option A — Download Prebuilt Portable `.exe`
Grab `nux-windows-x64.zip` from the [**Releases**](https://github.com/KAVORANEWS/nux-daw/releases) page (or the latest [GitHub Actions](https://github.com/KAVORANEWS/nux-daw/actions) run), extract it anywhere, and launch `nux.exe`.

### Option B — Build from Source on Windows 10 / 11

#### 1. One-Command Toolchain Setup
Installs **Git**, **GitHub CLI (`gh`)**, **CMake**, **Ninja**, **Visual Studio 2022 Build Tools** (MSVC x64 + Windows 11 SDK), and **VS Code** automatically via `winget`:

```powershell
git clone https://github.com/KAVORANEWS/nux-daw.git
cd nux-daw
Set-ExecutionPolicy -Scope Process Bypass
.\scripts\setup-windows.ps1 -PreFetchJuce
```

#### 2. Build, Self-Test & Launch

```powershell
# Build Release x64, run the 17-point studio verification suite, and launch nux:
.\scripts\build-windows.ps1 -Test -Run

# Create a portable zip bundle in dist\nux-windows-x64.zip:
.\scripts\build-windows.ps1 -Package
```

The compiled executable is placed at `build\nux_artefacts\Release\nux.exe`. You can also open the root folder directly in **Visual Studio 2022** (*Open a local folder*) or **VS Code** (*CMake Tools*).

#### Optional: Native Steinberg ASIO Driver Support
WASAPI works out of the box on Windows. To compile with Steinberg's ASIO SDK as well:
```powershell
.\scripts\build-windows.ps1 -AsioSdkDir "C:\SDKs\ASIOSDK"
```

---

## Command-Line Utilities

`nux` supports headless verification and automation flags in addition to normal studio launch:

```powershell
# Open a project directly
nux.exe MyTrack.nux

# Run the 17-check headless DSP, Synth, Automation, Undo/Redo & Export self-test
nux.exe --self-test --self-test-report report.txt

# Render live UI screenshots of all studio views into a directory
nux.exe --screenshot docs/screenshots
```

---

## Architecture Overview

```text
Source/
  Common.h                  Version constants, 12-colour studio palette, musical scale math
  Main.cpp                  Application lifecycle, CLI (--self-test / --screenshot), main window
  Engine/
    Clip.h                  AudioData, MidiNote, Marker, AutomationPoint, StepPattern, Clip
    NuxSynth.h              12-voice PolyBLEP SuperSaw/Pulse/FM Synth + Cytomic SVF + 808 Drum Kit
    Track.h / Track.cpp     Channel strip (EQ, Drive, Comp, Delay, Reverb), dual VST3 slots, step MIDI
    AudioEngine.h / .cpp    Real-time lock-safe audio callback, 64-step Undo/Redo, .nux v2 I/O, stems/mixdown
    SelfTest.h              17-assertion automated studio verification suite
  UI/
    NuxLookAndFeel.h        Dark obsidian + neon violet/mint studio theme
    Meter.h                 Peak-hold stereo ballistics meter
    PluginWindow.h          Floating VST3 instrument & FX editor windows
    SyncViewport.h          Scroll-synchronized timeline viewport
    TransportBar.h / .cpp   Undo/Redo, transport, loop, click, count-in, tap tempo, master limiter
    ArrangementView.h/.cpp  Track headers, marker ruler, clips, fades, automation curves
    MixerView.h / .cpp      Channel strips, EQ/FX knobs, VST3 slots, master bus
    SynthEditorView.h/.cpp  Oscillator, SVF filter response, interactive ADSR & live chord pads
    StepSequencerView.h/.cpp 16/32-step 808 drum grid, swing, groove presets & timeline bounce
    PianoRoll.h / .cpp      MIDI note editor, scale highlighting/lock, quantize & velocity lane
    MainComponent.h / .cpp  Menu bar, global shortcuts, tabbed studio dock & dialogs
```

---

## Sinhala / Singlish Guide (සිංහල / Singlish උපදෙස්)

**nux v1.0** kiyanne C++17 saha JUCE 8 walin Windows walata sampurnayenma hadapu Studio Digital Audio Workstation (DAW) ekak.

### 1. Windows PC eke Install saha Build karana widiha
1. PowerShell open karala repo eka clone karaganna:
   ```powershell
   git clone https://github.com/KAVORANEWS/nux-daw.git
   cd nux-daw
   Set-ExecutionPolicy -Scope Process Bypass
   ```
2. Okkoma build tools (Git, GitHub CLI `gh`, CMake, Ninja, Visual Studio 2022 C++ Build Tools, VS Code) eka para install karaganna:
   ```powershell
   .\scripts\setup-windows.ps1 -PreFetchJuce
   ```
3. `nux.exe` build karala, self-test 17ma check karala, kelinma open karanna:
   ```powershell
   .\scripts\build-windows.ps1 -Test -Run
   ```
   *(Natham GitHub **Releases** page eken `nux-windows-x64.zip` download karala kelinma `nux.exe` run karannath puluwan!)*

### 2. Studio Features Pawichchi Karana Widiha
- **Demo Song Play Karanna:** App eka open weddima *"Neon Horizon"* 5-track demo song eka load wela thiyenne. `Space` press karala ahala balanna! (`File -> Load Demo Song` walin ona welawaka aye ganna puluwan).
- **Tracks Hadanna:** Wam paththe uda thiyena `+Audio`, `+Synth`, `+Drums` buttons click karanna.
- **Synth & 808 Drum Rack (`F2`):** SuperSaw, FM Lead, Pluck Arp, 808 Sub Bass presets maru karanna; Filter Cutoff, ADSR envelope, Drive, Delay, Reverb hadanna; Live Pads click karala play karanna.
- **Step Sequencer (`F3`):** 808 Kick, Snare, Clap, Hi-Hats beats click karala hadanna (`Shift+Click` walin Accent/Ghost velocity). **Write to Timeline** click kalama beat eka kelinma Arrangement ekata MIDI clip ekak widihata watenawa!
- **Piano Roll (`F4`):** MIDI clip ekak double-click karama open wenawa. Scale Lock (*Minor, Major, Pentatonic...*), **Quantize**, `-1/+1` Transpose saha yata thiyena Velocity bars wenas karanna puluwan.
- **Automation & Fades:** Track header eke `A` button eka obala green volume curve eka double-click karala points danna. Audio clips wala uda kon deken Fade-In / Fade-Out drag karanna; right-click menu eken Pitch Shift saha Reverse karanna.
- **VST3 Plugins & Export:** Mixer (`F1`) eke `+ VST3 FX` click karala PC eke thiyena VST3 plugins scan karala load karanna. `File -> Export Mixdown` (`Ctrl+E`) walin **WAV / FLAC / OGG** ho `Ctrl+Shift+E` walin **All Track Stems** export karaganna!

---

## License

`nux` uses the [JUCE 8](https://juce.com) framework (dual-licensed under AGPLv3 / Commercial). Distributing compiled binaries is subject to JUCE's licensing terms — see <https://juce.com/legal/juce-8-licence/>.
