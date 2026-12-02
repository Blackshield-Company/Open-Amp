![Open-Amp](.github/preview.png)

<p align="center">
  <img src=".github/assets/synthalorian-idle-128.gif" width="128" height="128" alt="The synthalorian: a pixel-art figure in a black helmet with a pink T-visor, idling">
</p>
<p align="center"><em>A cross-platform guitar amp and effects processor. Plug in and ride the synthwave.</em></p>

# Open Amp

![Version](https://img.shields.io/badge/version-1.2.0-blue)
![License](https://img.shields.io/badge/license-Apache--2.0-green)

A professional cross-platform guitar amplifier and effects processor synthwave edition.

## ✨ What's New (v1.2.0)

- **Fixed Android audio architecture** - Blocking input reads with lock-free ring buffer eliminate dropouts and silence
- **Noise Gate, Compressor, EQ** - Now fully wired into the Android signal chain (Input → Gate → Comp → EQ → Effects → Amp)
- **Working tuner** - Real-time chromatic pitch detection with note name and cents display, toggle on/off
- **Modulation, Cabinet, Acoustic Sim, Harmonizer** - All four effect categories now process audio in Android builds
- **Preset serialization** - All new effect parameters save and load correctly across platforms

## 📱 Platforms
- **Linux** - Qt 6 UI with PipeWire/ALSA audio
- **Android** - Kotlin UI with Oboe audio engine
- **iOS** - SwiftUI interface with AVAudioEngine

## Project Structure

```
openamp/
├── dsp-core/                    # Shared C++ DSP engine
│   ├── include/openamp/          # Public headers
│   │   ├── amp_simulator.h
│   │   ├── effect_chain.h
│   │   ├── plugin_interface.h
│   │   ├── preset_store.h
│   │   ├── input_processor.h
│   │   └── dsp_utils.h
│   ├── src/                     # Core implementation
│   └── plugins/                 # Effect plugins (12 total)
│       ├── distortion/          # 4 types: Overdrive, Fuzz, Tube, HardClip
│       ├── delay/               # Normal, PingPong, Slapback, Tape modes
│       ├── reverb/              # Hall, Room, Plate, Spring types
│       ├── eq/                  # 10-band parametric EQ
│       ├── compressor/          # Studio compressor
│       ├── modulation/          # Chorus, Flanger, Phaser, Tremolo, Vibrato
│       ├── noise_gate/          # Intelligent gate
│       ├── wah/                 # Auto-wah / envelope filter
│       ├── tuner/               # Chromatic tuner
│       ├── looper/              # Loop station
│       ├── metronome/           # Click track
│       └── recorder/            # Audio recording
│
├── linux/                       # Linux app
│   └── src/
│       ├── audio/               # PipeWire & ALSA backends
│       ├── ui/                  # Qt 6 widgets
│       │   ├── main_window.cpp
│       │   ├── knob_widget.cpp
│       │   ├── pedal_widget.cpp
│       │   ├── meter_widget.cpp
│       │   ├── preset_browser.cpp
│       │   └── ...
│       └── main.cpp
│
├── android/                     # Android app
│   └── app/src/main/
│       ├── cpp/                 # JNI bridge + audio engine
│       ├── java/                # Kotlin UI
│       └── assets/presets/      # 100 factory presets
│
├── ios/                         # iOS app
│   └── Open Amp/
│       ├── AudioEngine.swift    # Swift audio engine
│       ├── OpenAmpApp.swift      # App entry point
│       ├── Resources/Presets/   # 100 factory presets
│       └── Views/               # SwiftUI views
│
└── presets/
    └── factory/                 # 100 presets (.preset files)
```

## Presets (100 Total)

### Clean & Vintage (1-4, 36-40, 52, 61-69, 86-89, 92)
- Clean Sparkle, Jazz Box, Glassy Shimmer, Acoustic Sim
- Surf Wash, Twangy Tele, Dark Jazz, Funk Slap, Motown Clean
- Neo Soul Clean, Spank Plank, Warm Fat Clean, Edge Breakup
- Comp Studio, Classical Nylon, Flat Response, Pedal Platform
- Small Combo, Headroom Max, Acoustic Rock, Singer Songwriter
- Fingerpicking, Studio Clean

### Rock (5-8, 49-51, 53-54, 63, 70-73, 91, 97-98)
- Edge Crunch, Blues Driver, Vintage Crunch, Plexi Crunch
- Chicago Blues, Delta Bottleneck, Country Chicken, R&B Comp
- Slash Lead, Edge Breakup, Brit Pop Crunch, Indie Jangle
- Alt 90s Crunch, Garage Raw, Christian Rock, Jam Track, Live Loud

### High Gain (9-12, 41-43, 55-59, 76-79)
- Heavy Lead, Modern High Gain, Classic Metal, Brown Sound
- Punk Power, Grunge Sludge, Stoner Doom
- Metalcore Rhythm, Progressive Djent, Blackened Crunch
- Thrash Attack, Glam Arena
- Metal Rhythm, Metal Lead, Drop Tuned, Neoclassical

### Ambient & Atmospheric (13-16, 44-45, 74-75, 80-82)
- Ambient Clean, Shimmer Pad, Spacey Echo, Swell Builder
- Post Rock, Shoegaze Wall, Psych Reverse, Tape Wobble
- Synth Lead, Ambient Pad, Ethereal

### Fuzz & Specialty (17-20, 83-85)
- Fuzz Stomp, Octave Fuzz, Tone Bender, Velcro Fuzz
- Glitch Stutter, LoFi Grit, Bit Crusher

### Effects Showcase (21-26)
- Chorus Dreams, Flanger Jet, Phaser Space, Tremolo Vintage
- Wah Funk, Wah Cry

### Utility (27-30, 64-69, 93-96, 99-100)
- Quiet Practice, Looper Setup, Recording Direct, Live Stage
- DI Recording, Reamping Prep, Practice Quiet, Headphones Late
- Festival Main, Stadium Huge

### Bass (31-35)
- Bass Clean, Bass Overdrive, Bass Synth

## Building

## 🚀 Verified Build

### Linux
```bash
cd linux
./build.sh
./build/openamp
```

**Requirements:**
- Qt 6 (Core, Widgets, Quick, QuickControls2)
- PipeWire or ALSA
- CMake 3.20+
- C++17 compiler

### Android
1. Open `android/` in Android Studio
2. Sync Gradle files
3. Build and run on device

### iOS
1. Open `ios/Open Amp.xcodeproj` in Xcode
2. Select your target device
3. Build and run

## 🔊 Audio Specifications

- **Sample Rate:** 44.1kHz - 192kHz (48kHz recommended)
- **Buffer Size:** 64 - 4096 samples (256 recommended for low latency)
- **Latency:** ~5ms at 48kHz/256 samples
- **Backends:** PipeWire recommended, ALSA fallback supported
- **Bit Depth:** 32-bit float internal processing

## Troubleshooting

### No sound / device not detected

Prefer PipeWire first.

```bash
# Verify PipeWire is running
pactl info
# Should show: Server Name: pulseaudio  (PipeWire-compatible)
```

If PipeWire is unavailable, force ALSA:

```bash
cd linux && mkdir -p build && cd build
cmake .. -DUSE_PIPEWIRE=OFF -DUSE_ALSA=ON
make -j"$(nproc)"
./openamp
```

### Crackles / dropouts

- Lower buffer size first, then increase if needed
- Use PipeWire with realtime scheduling where possible
- Ensure CPU governor is not power-saving during performance use

## Signal Chain

```
Input → Gain → Noise Gate → Compressor → EQ → Distortion → Amp → IR Loader → Cabinet → Modulation → Acoustic Sim → Harmonizer → Delay → Reverb → Output
```

## Effect Algorithms

### Distortion (v1.1)
- **Overdrive:** Asymmetrical soft clipping (Tube Screamer style)
- **Fuzz:** Octave fuzz with transistor clipping
- **Tube:** Realistic tube saturation with positive/negative asymmetry
- **Hard Clip:** Aggressive digital clipping

### Delay (v1.1)
- **Normal:** Classic digital delay
- **PingPong:** Stereo bouncing delay
- **Slapback:** Quick echo with no feedback
- **Tape:** Wow/flutter modulation with LP filtering

### Reverb (v1.1)
- **Hall:** Large concert hall
- **Room:** Small to medium room
- **Plate:** Classic plate reverb
- **Spring:** Vintage spring tank simulation
- Pre-delay and width controls

## 🎛️ MIDI Control

The app responds to standard MIDI CC messages:

| CC | Parameter |
|----|-----------|
| 7 | Master Volume |
| 11 | Expression |
| 20 | Drive |
| 21 | Delay Mix |
| 22 | Reverb Mix |
| 23 | Delay Time |
| 24 | Reverb Room |

## 📄 License

Apache-2.0 — see [LICENSE](LICENSE) for details.

## 🎹 Credits


*This is the wave. 🎹🦞🌆*

---

## ☕ Support the Developer

If this project saved you time, solved a problem, or just made your day a little more neon, you can fuel the next one:

[![Buy Me A Coffee](https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png)](https://buymeacoffee.com/synthalorian)

## License

[Apache-2.0](LICENSE)

---

<p align="center">
  <img src=".github/assets/synthalorian-idle-128.gif" width="32" height="32" alt="The synthalorian sprite"><br>
  <sub>Built by <a href="https://github.com/synthalorian">the synthalorian</a></sub>
  <br><sub>AI-assisted art: the banner image at the top of this README was made with AI image tools. The synthalorian sprite is code-drawn pixel art.</sub>
</p>
