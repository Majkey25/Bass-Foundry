# Bass Foundry

Bass Foundry is a two-channel VST3 effect for electric bass. Keep a round fingerstyle sound on Clean and a driven sound on Dirty, then switch between them with one button or automate the change in your DAW. Both channels keep their own settings.

![Bass Foundry on the Dirty channel with Flying Whales selected. The display shows the EQ and cabinet response between the main controls and the EQ dials.](docs/dirty.png)

## Dial in a sound

1. Insert Bass Foundry on an instrument input or a recorded bass track. On a stereo track, choose **Left**, **Right** or **Sum** under Source. The default is Left. A mono input uses its only channel.
2. Select **Clean** or **Dirty** and click the preset name. Clean starts with Cosmic Groove. Dirty starts with Flying Whales. Both channels offer the same six circuits and thirty controls.
3. Set **Split** under Dynamics to keep low notes out of the drive circuit. Adjust **Low mix** for weight, **Drive** for saturation and **Blend** for the balance of clean and driven highs.
4. Hover over the EQ graph to read the gain at a frequency. The curve shows the bass shelf, body, bite, treble and cabinet filter with the Air blend. It excludes the dynamics, distortion and time effects.
5. Click a value to type it, or double-click a knob to reset that control. An asterisk marks a changed preset. **Save as** stores the current channel under a new name. The DAW session stores both channels.

Use **Dry** to compare the selected input with the processed sound. A soft guard limits output peaks to about −1.1 dBFS in both modes. The channels crossfade over 10 ms. Automating **Channel** keeps both effects chains running during a switch.

![Bass Foundry on the Clean channel with Cosmic Groove, Valve, and the Dynamics controls selected.](docs/clean.png)

## Presets

The plug-in includes 10 Clean and 14 Dirty factory presets. The arrows step through the active channel's factory bank. Try Rubber Funk for an envelope filter, Hysteria Fuzz for octave and synth layers, or Drop G Iron for low tunings.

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

Bench hosts the VST3, checks state recall and renders a synthetic stereo input. It also tests the processor's factory presets, input isolation, channel switching, output guard, sample rates and EQ display. It writes audio, state files and editor snapshots to the output folder. Use a disposable folder because repeated runs replace those files. The preset test creates and removes a uniquely named temporary patch in the user library.

## License

The original Bass Foundry source, documentation and presets are available under the [MIT License](LICENSE). JUCE is an external dependency with [its own license](https://github.com/juce-framework/JUCE/blob/9.0.3/LICENSE.md). Distribution of a build that includes JUCE must also follow the applicable JUCE terms, either AGPLv3 or the commercial JUCE license.
