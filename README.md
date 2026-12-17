# Bass Foundry

Bass Foundry is a two-channel VST3 effect for electric bass. Keep a round fingerstyle sound on Clean and a driven sound on Dirty, then switch between them with one button or automate the change in your DAW. Both channels keep their own settings.

![Bass Foundry on the Dirty channel with Flying Whales selected. The display shows the EQ and cabinet response between the main controls and the EQ dials.](docs/dirty.png)

## Dial in a sound

1. Insert Bass Foundry on an instrument input or a recorded bass track. On a stereo track, choose **Left**, **Right** or **Sum** under Source. The default is Left. A mono input uses its only channel.
2. Select **Clean** or **Dirty** and click the preset name. Clean starts with Cosmic Groove. Dirty starts with Flying Whales. Both channels offer the same six circuits and thirty controls.
3. Set **Split** under Dynamics to keep low notes out of the drive circuit. Adjust **Low mix** for weight, **Drive** for saturation and **Blend** for the balance of clean and driven highs.
4. Drag **Body** or **Bite** in the graph to change frequency and gain together. Drag **Cab cut** horizontally. Hover over the curve to read the combined EQ and cabinet gain. Hover over a Body or Bite handle to see that band's setting.
5. Toggle **Output spectrum** to show the mono sum of the processed output behind the curve. The bars run from −72 to 0 dBFS. The scale on the left applies to the EQ curve, which includes the Air blend and excludes dynamics, distortion and time effects.
6. Click a value to type it, or double-click a knob to reset that control. An asterisk marks a changed preset. **Save as** stores the current channel under a new name. The DAW session stores both channels.

Use **Dry** to compare the selected input with the processed sound. A soft guard limits output peaks to about −1.1 dBFS in both modes. The channels crossfade over 10 ms. Automating **Channel** keeps both effects chains running during a switch.

![Bass Foundry on the Clean channel with Cosmic Groove, Valve, and the Dynamics controls selected.](docs/clean.png)

## Presets

Scroll over the preset name or use the arrows to step through the active channel's factory sounds and saved presets. Scrolling stops when you have unsaved edits. Save those changes or use an arrow to replace them. The footer shows the sound waiting on the other channel.

The plug-in includes 11 Clean and 15 Dirty factory presets. **Cosmic Groove** emphasizes low mids for muted fingerstyle. **Gritty Bass** keeps a clean low band below 110 Hz and adds parallel drive above it. **Universal Bass** starts with gentle valve saturation for use with external effects. Try Rubber Funk for an envelope filter, Hysteria Fuzz for octave and synth layers, or Drop G Iron for low tunings.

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

## Test

```powershell
& '.\build\Bench_artefacts\Release\Bench.exe' '.\build\BassFoundry_artefacts\Release\VST3\Bass Foundry.vst3' --tone '.\build\checks'
```

Bench hosts the VST3, checks state recall and renders a synthetic stereo input. It tests the factory presets, input isolation, channel switching, output guard, sample rates, EQ response and spectral levels. It also simulates scrolling and dragging an EQ point during channel automation. It writes audio, state files and editor snapshots to the output folder. Use a disposable folder because repeated runs replace those files. The preset test creates and removes a uniquely named temporary patch in the user library.

## License

The original Bass Foundry source, documentation and presets are available under the [MIT License](LICENSE). JUCE is an external dependency with [its own license](https://github.com/juce-framework/JUCE/blob/9.0.3/LICENSE.md). Distribution of a build that includes JUCE must also follow the applicable JUCE terms, either AGPLv3 or the commercial JUCE license.
