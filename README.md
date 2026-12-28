# Bass Foundry

Bass Foundry is a two-channel VST3 effect for electric bass. Keep a round fingerstyle sound on Clean and a driven sound on Dirty, then switch between them with one button or automate the change in your DAW. Both channels keep their own settings.

**[Download the Windows x64 VST3](https://github.com/Majkey25/Bass-Foundry/releases/latest)** · [Watch the VU meters](https://github.com/Majkey25/Bass-Foundry/releases/download/v1.4.0/Bass-Foundry-1.4-Analog.mp4) · [Listen to the same riff through six presets](https://github.com/Majkey25/Bass-Foundry/releases/download/v1.3.0/Bass-Foundry-1.3.0-demo.mp3)

Extract the Windows archive and copy the entire `Bass Foundry.vst3` folder into `%LOCALAPPDATA%\Programs\Common\VST3`. Scan that location in your DAW. The build is unsigned. Bass Foundry takes audio from a bass or a recorded track. For MIDI, put a bass instrument before it.

![Analog view with Cosmic Groove selected. Two amber input and output VU meters sit between a valve window and the peak and gain reduction indicators.](docs/clean.png)

## Choose an appearance in 1.4

Click **Appearance** at the top right and select a preview. To keep the current layout, click outside the panel or use the close button. Your DAW session remembers the layout and VU reference for each instance. Switching views leaves both channels and their settings intact.

- **Analog** opens by default. Choose **EQ graph** to replace the illuminated meters with the interactive display. **VU meters** brings the needles back. The lower row switches between EQ and the five other control pages.
- **Modern** shows the EQ curve and output spectrum above the main knobs. Select EQ, Dynamics, Effects, Advanced, Voicing or Motion to change the lower row.
- **Simple** starts with six faders, input and output levels, gain reduction, circuit and source. **All controls** opens the full editor in the light theme. **Main only** returns to the faders.

![Simple view on the Clean channel. Six faders control Input, Comp, Drive, Blend, Width and Output.](docs/simple.png)

The two VU needles track average signal level. The input follows the selected source. The output averages the absolute levels of the two channels. For a steady sine wave, the needles reach about 99% of their final position in 300 ms. The default 0 VU reference is a sine peaking at −18 dBFS. Click the reference under the valves to choose −18, −14, −10 or −6 dBFS. A higher reference gives loud signals more room on the scale. The peak indicators still show fast transients in dBFS. The valves and circuit board are decorative.

## Dial in a sound

1. Insert Bass Foundry on an instrument input or a recorded bass track. On a stereo track, choose **Left**, **Right** or **Sum** under Source. The default is Left. A mono input uses its only channel.
2. Select **Clean** or **Dirty** and click the preset name. Clean starts with Cosmic Groove. Dirty starts with Flying Whales. Both channels offer the same six circuits and 42 knobs.
3. Set **Split** under Dynamics to choose where the upper preamp starts. Adjust **Low mix** for weight, **Drive** for saturation and **Blend** for the balance of clean and driven highs. Leave **Low drive** at zero to keep the bottom clean.
4. Drag **Body** or **Bite** in the graph to change frequency and gain together. Drag **Cab cut** horizontally. Hover over the curve to read the combined EQ and cabinet gain. Hover over a Body or Bite handle to see that band's setting.
5. Toggle **Output spectrum** to show the mono sum of the processed output behind the curve. The shaded spectrum spans −72 to 0 dBFS. The scale on the left applies to the EQ curve, which includes the Air blend and excludes dynamics, distortion and time effects.
6. Click a value to type it, or double-click a knob to reset that control. An asterisk marks a changed preset. **Save as** stores the current channel under a new name. The DAW session stores both channels.

Use **Dry** to compare the selected input with the processed sound. A soft guard limits output peaks to about −1.1 dBFS in both modes. The channels crossfade over 10 ms. Automating **Channel** keeps both effects chains running during a switch.

### Shape the attack and space

On **Voicing**, turn **Punch** down for softer attacks or up for more pick definition. **Sub octave** adds a divided voice below the note. Play one note at a time for reliable tracking. Try **Low drive** to add harmonics below the split. Higher **Body Q** and **Bite Q** narrow their EQ bands. **Wah Q** adjusts resonance when Auto wah is active.

On **Motion**, **LFO rate** sets the speed of Phaser and Tremolo together. Turn up **Echo** on Effects, then set **Echo time** from 40 to 750 ms. At 120 BPM, try 375 ms for dotted eighths. **Room** adds stereo reflections, and **Decay** adjusts their length.

![Modern view on the Dirty channel with Flying Whales, Grind and the EQ controls selected.](docs/dirty.png)

## Presets

Scroll over the preset name or use the arrows to step through the active channel's factory sounds and saved presets. Scrolling stops when you have unsaved edits. Save those changes or use an arrow to replace them. Hover over Clean or Dirty to see the saved sound on that channel.

The plug-in includes 17 Clean and 21 Dirty factory presets. **Cosmic Groove** emphasizes low mids for muted fingerstyle. **Gritty Bass** keeps a clean low band below 110 Hz and adds parallel drive above it. **Universal Bass** starts with gentle valve saturation for use with external effects. Try Bubble Funk for a resonant envelope filter, Dub Chamber for a low octave with repeats, or Square Pulse for rhythmic synth bass.

Version 1.4 reads existing sessions and version 1 preset files. New preset files use version 2 to store the extra controls. Keep the original files if you also use an older version of the plug-in.

The [Presets](Presets) folder adds six optional sounds. Copy its Clean and Dirty folders into `%APPDATA%\Majkey Lab\Bass Foundry\Presets` on Windows. Keep any settings you already saved there. Open the preset menu again to see the new entries under **My Presets**.

| Clean | Dirty |
| --- | --- |
| RHCP · Californian Slap | Royal Blood · Split Octave |
| Joy Division · High Strings | Tool · Spiral Pick |
| Primus · Elastic Pop | Black Sabbath · Vintage Growl |

Artist and song names describe the inspiration for these original settings. The artists have no affiliation with the project. Bass Foundry needs no external amp models, samples or other plug-ins.

## Build on Windows x64

Use an x64 Visual Studio developer shell with a C++20 compiler, CMake 3.22 or newer, Ninja and Git. The build uses [JUCE 9.0.3](https://github.com/juce-framework/JUCE/tree/9.0.3). Run these commands from the repository root.

```powershell
git clone --branch 9.0.3 --depth 1 https://github.com/juce-framework/JUCE.git build/deps/JUCE
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_PATH="$PWD/build/deps/JUCE"
cmake --build build --target BassFoundry_VST3 Bench -j 3
```

If you already have JUCE, point `JUCE_PATH` at that checkout. To install, copy the entire `build\BassFoundry_artefacts\Release\VST3\Bass Foundry.vst3` folder into `%LOCALAPPDATA%\Programs\Common\VST3` and scan that location in your host.

The appearance picker uses the three PNG files under `docs`. After changing a layout, run Bench with `--tone`, copy `clean.png`, `dirty-modern.png` and `clean-simple.png` to `docs/clean.png`, `docs/dirty.png` and `docs/simple.png` respectively, then rebuild both targets.

## Test

For a quick DSP check, run these commands from the repository root in an x64 Visual Studio developer shell. This builds one C++20 file without JUCE. It checks the EQ and cabinet response, voicing and motion controls, octave divider and room delay timing.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
cl /nologo /std:c++20 /EHsc /O2 /MD /DNDEBUG /Fo:build\DspCheck.obj /Fe:build\DspCheck.exe Source\DspCheck.cpp
if ($LASTEXITCODE -eq 0) { .\build\DspCheck.exe }
```

For the full check, build both targets above and run Bench before submitting a change. It runs the same DSP checks and tests the plug-in in a VST3 host.

```powershell
& '.\build\Bench_artefacts\Release\Bench.exe' '.\build\BassFoundry_artefacts\Release\VST3\Bass Foundry.vst3' --tone '.\build\checks'
```

Bench hosts the VST3, checks state recall and renders a synthetic stereo input. It tests the factory presets, input isolation, channel switching, output guard, sample rates, EQ response and spectral levels. It tests the appearance picker, fader gestures, VU calibration and meter timing. It also simulates scrolling and dragging EQ points during channel automation. It writes audio, state files and editor snapshots to the output folder. Use a disposable folder because repeated runs replace those files. The preset test creates and removes a uniquely named temporary patch in the user library.

## Contributing

Anyone can contribute. See [Contributing](CONTRIBUTING.md) for the fork-and-PR process and how to check your change.

## License

The original Bass Foundry source, documentation and presets are available under the [MIT License](LICENSE). The Windows binary includes [JUCE 9.0.3](https://github.com/juce-framework/JUCE/blob/9.0.3/LICENSE.md) and is distributed under the [GNU AGPLv3](https://www.gnu.org/licenses/agpl-3.0.html). The release includes the license and a separate corresponding source archive with JUCE and the build files.
