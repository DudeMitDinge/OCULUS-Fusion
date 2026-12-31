# OCULUS Fusion · User guide

Fusion processes the bass track. The kick is a separate reference signal. Start with one kick, one bass and the group effects bypassed so you can hear the change.

## Set up the sidechain

1. Insert the effect on your bass track. In Live, open the plug-in device's sidechain controls and choose your kick track. Send the kick to the auxiliary input, leaving its main output unchanged.
2. Select **Audio** in the lower left. Start playback. The orange trace should follow the kick. If it does not, check the send level and **Key-Schwelle** under **Regler**.
3. Choose **DUCK → Formen** and select a curve. The initial drawing is flat at 100%. With PHASE and SPACE off, that is a useful dry starting point.
4. Use **Bypass** to compare in the mix. Listen for the first bass note as the kick decays. Set the curve before adding other processing.

**MIDI** can trigger a curve from note-on messages. **Host 1/4** follows quarter notes during playback. A timing trigger does not provide the kick waveform. Keep the audio key connected for Guard and SPACE.

## DUCK · Draw the return

![Full quarter-note drawing](docs/duck.png)

The horizontal axis starts at the trigger and covers the selected Rate, from a sixteenth to one bar or Free in milliseconds. The vertical scale shows how much bass passes. Drag a point up for more bass and down for less. Double-click empty space to add a point. Select a point to edit its time or value. Drag a segment to bend it. **Löschen** removes a selected interior point. **Raster** controls snapping.

**Depth** scales the envelope. At 0% there is no volume ducking. At 100% the full envelope applies. **Fusion** shapes the handover to the first bass note. At 100% it follows the drawing. Turn it down for a softer first note. Use Bypass to compare the entire effect.

**Fade** sets the entry into the dip. **B1-Versatz** moves the first bass landmark. Keep **Fix** for a hand-timed offset. Learn 16 observes a run of hits. Auto follows timing changes. Use Fix for a continuous signal with no clear onset.

## PHASE · Inspect an overlap

At 207 BPM one sixteenth takes 72.46 ms. In a kick followed by three bass notes, B1 is the first of those notes. Pick **1/16 Roll** for that entry, **1/8 Offbeat** for an eighth-note gap, or **Free** to move both edges of the allowed window. The note value sets the expected entry. The correction length has its own control. At a 0 ms start, analysis still needs real samples.

| Control | What to listen for |
| --- | --- |
| Aus | No phase processing. |
| Manuell | Set a fixed angle for the selected band. Start at zero and listen to the kick and bass together. |
| Guard · FAST | A decision on the current hit. Try this first for changing notes. |
| Guard · SUB | A low-frequency estimate when harmonics or a bright attack obscure the fundamental. |
| Guard · MEMORY | Repeated, consistent hits. The first two matching hits establish the pattern. Changing the search band can restart learning. |

Open **Regler**. **Mitte** accepts the sounding note or Hz. A0 means 55 Hz and A3 means 440 Hz. **Breite → HT** sets the number of semitones on each side. At A0, ±3 HT covers F#0 through C1. **Hz** recalls a separate full bandwidth in hertz. The readout shows the limits. Guard searches from 24 to 210 Hz. In manual mode the displayed endpoints are the filter's half-power points.

Guard also checks overlap and phase. A note inside the band can still be left alone. For sustained material, use **Dauerton** only if a correction may outlast the usual window. Leave it off for separate rolling notes.

| Before PHASE | After PHASE |
| --- | --- |
| ![Before](docs/phase-before.png) | ![After](docs/phase.png) |

Select one of the last eight hits to hold it. **Sub < 100 Hz** isolates low frequencies in the display. **Ohne PHASE** and **Mit PHASE** compare the same hit. The gain value relates to the measured low-frequency sum of the kick and bass in that window. It is specific to the hit. It is neither the track fader level nor a promised gain.

## SPACE · Share the low end

![SPACE with the live spectrum and peak reduction](docs/space.png)

Drag the two upper handles to bound the analysis range. Orange shows the kick and turquoise shows the bass. The blue curve shows reduction, with the dashed line marking the maximum. Use **Stärke** for amount and **Release** for recovery. Start low and check the next note. The display smooths the trace over time so a brief dip is readable. Its visual decay is separate from the audio release.

## Save and recall

- **Formen** saves a drawing for use with another setup.
- **Presets** saves the full sound, including rate, trigger, band settings and processing modes.
- **Als Standard festlegen** makes your settings the starting point for new instances. A saved project restores its own settings.
- **?** toggles the tooltips. The four corners switch focus mode. Open **Regler** for detailed parameters.

If a short, pitched kick tail changes quickly, compare Guard with a manually tuned setting. With a held sub, listen for sidebands when a short correction ends. Check the mix again with the group processing restored.
