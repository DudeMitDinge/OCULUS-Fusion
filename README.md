# OCULUS Fusion

A free sidechain effect for kick and bass. Draw the volume curve, compare the two waveforms and take a little energy out of the frequencies they share. Designed around fast rolling basslines, with separate timing for offbeats and sustained notes.

**[Windows x64 · VST3](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/OCULUS-Fusion-1.0.0-Windows-x64.msi)** &nbsp;·&nbsp; **[macOS Universal · VST3 + AU](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/OCULUS-Fusion-1.0.0-macOS-Universal.pkg)** &nbsp;·&nbsp; **[User guide](GUIDE.md)**

![The DUCK editor at 207 BPM with a quarter-note curve and three bass notes](docs/duck.png)

## Start with one beat

Put Fusion on your bass track and route your kick to its sidechain. Leave the kick on its own track. In **DUCK**, select a shape under **Formen** or double-click to add a point. The initial curve is flat, so a fresh instance leaves the sound alone.

- **DUCK** sets how much bass you hear at each point between kicks. Bend the segments and save the drawing or the complete preset.
- **PHASE** lets you compare the last eight kicks. Overlay the sub waveforms and set the search range by note or frequency. Use a manual angle or pick FAST, SUB or MEMORY.
- **SPACE** displays the two spectra and the cut applied to the bass where they overlap. Its release is independent of the ducking curve.

![PHASE comparing the kick with the processed sub for one selected hit](docs/phase.png)

## Before you install

Version **1.0.0 · Public Preview 1** has a German interface and an English guide. The plug-in reports zero samples of latency. Automatic phase decisions need incoming audio and take time within a note.

Close your DAW before updating. The Windows installer is unsigned. The macOS package is unsigned and has no Apple notarization. Security settings may block installation. The Mac build targets macOS 12 or later on Apple silicon and Intel. For support, [open an issue](https://github.com/DudeMitDinge/OCULUS-Fusion/issues) with your DAW, OS, plug-in format and the steps to reproduce the problem.

## Source and verification

[Release files and SHA-256 checksums](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/tag/v1.0.0-preview.1) · [Windows build](BUILD.txt) · [Mac build](macos/README.md)

The plug-in is available under the [GNU AGPLv3](LICENSE). The complete sources and build scripts are separate from the installers. Included dependencies and fonts retain their own licenses. See [JUCE](JUCE-9.0.7/LICENSE.md) and [font notices](Plugin/graphics/fonts).

Made by [OCULUS](https://www.oculus-music.de).
