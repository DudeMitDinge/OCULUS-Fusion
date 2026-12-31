![OCULUS Fusion](docs/hero.jpg)

# OCULUS Fusion

Your kick and your bass are fighting. This sorts it out. It's a free phase correction tool for Windows and macOS, made for 200+ BPM.

**[Download for Windows](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/OCULUS-Fusion-1.0.0-Windows-x64.msi)** (VST3, 4.25 MB) &nbsp;|&nbsp; **[Download for macOS](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/OCULUS-Fusion-1.0.0-macOS-Universal.pkg)** (VST3 and AU, 24 MB) &nbsp;|&nbsp; **[User guide](GUIDE.md)** &nbsp;|&nbsp; **[Take a look](https://www.oculus-music.de/stuff/fusion/)**

## Why this exists

I tried paid phase correction plugins. I tried free ones. At 200+ BPM I didn't find a single one that worked reliably for the way I make music. I wanted more control, and more precision on the stuff I actually care about. So yeah, now I have a phase plugin too. xD

## What you get

- **Phase correction only where you want it.** Type in your bass note, how far around it Fusion should look and how long it may mess with your sound. In a roll it's out of the way before the second bass note.
- **Lazy or picky, both work.** Guard listens to every kick and only steps in when the two really work against each other. Or go Manual and turn the angle yourself until it slaps.
- **Proof.** Pick one of your last eight kicks and flip between without and with PHASE. You get the difference in dB. If it got worse, it says so. No hard feelings.
- **Ducking.** Why not :) Draw the curve, save it and use it on the next track.
- **A bit of room.** SPACE turns the bass down only where it's sitting on top of your kick.

![One kick without PHASE. Kick and bass push in opposite directions.](docs/phase-before.png)

## First kick

1. Put Fusion on your bass and send your kick into its sidechain. The kick stays on its own track.
2. Select **Audio**, press play, open **PHASE** and choose **Guard**.
3. Open **Regler**. Your bass note goes under **Mitte**, the range around it under **Breite**. Yes, the buttons are in German :) The [user guide](GUIDE.md) is in English.

## Before you install

You need 64-bit Windows and a DAW that loads VST3 effects, or macOS 12 or later on Apple silicon or Intel and a DAW that loads VST3 or AU effects. Close your DAW first.

This is a public preview and the installers aren't signed yet, so Windows or macOS may warn you or block them. The checksums for [Windows](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/SHA256SUMS.txt) and [macOS](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/SHA256SUMS-macOS.txt) let you verify your download.

Something broken? [Tell me here](https://github.com/DudeMitDinge/OCULUS-Fusion/issues). It helps if you add your DAW, your system and whether you use VST3 or AU.

## Look inside

The code is open under the [GNU AGPLv3](LICENSE). To build it yourself, follow [BUILD.txt](BUILD.txt) for Windows or the [Mac notes](macos/README.md), or grab the complete source as a ZIP for [Windows](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/OCULUS-Fusion-1.0.0-Windows-x64-Source.zip) or [macOS](https://github.com/DudeMitDinge/OCULUS-Fusion/releases/download/v1.0.0-preview.1/OCULUS-Fusion-1.0.0-macOS-Universal-Source.zip). [JUCE](JUCE-9.0.7/LICENSE.md) and the [fonts](Plugin/graphics/fonts) keep their own licenses.

Made by [OCULUS](https://www.oculus-music.de).
