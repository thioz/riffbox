# Riffbox changelog

## 2.2.0

- Added Hall Delay and Mind Hall Delay with a Space control for blending stereo hall tails into the repeats.

- Restored vertical sliders in the 10-band graphic EQ.
- Restored Expand and Collapse in the Parametric EQ.
- Replaced the single-band Parametric block with a four-band EQ, draggable response graph and dedicated high-pass and low-pass filters with selectable slopes.

## 2.1.0

- Added an x86-64 Linux VST3 build and release package.

## 2.0.0

- Made the NAM and Cabinet IR knobs smaller and replaced the NAM Bass, Mid and Treble sliders with knobs.
- Moved Load file above the browser and added model or impulse details beside it. The browser highlights the current file.
- Replaced the remaining parameter sliders with knobs and removed all inspector bypass buttons. Double-click a block to toggle bypass.
- Drop an effect between blocks to insert it and shift the following effects right.
- Added ElHefe SD1, MuchTone OCD and Clean Boost pedals.
- NAM and IR browsers remember separate folders across sessions.

## 1.9.0

- Added a Doubler beside the output meter. Click the interlocking circles to simulate a second guitar take in stereo. It defaults to off and locks the current input selection while active.

## 1.8.0

- Added a chromatic strobe tuner beside the input selector. It reads the clean input and shows the nearest note, frequency and cents.
- Opening the tuner mutes the output. Use the popup's Mute toggle to listen while tuning, or close the tuner to restore output.

## 1.7.5

- Added a centered Pan knob to each NAM block. Double-click to reset it.
- Drop a NAM capture or impulse response directly onto a matching block or its open inspector.

## 1.7.1

- Restored flat chain blocks and added a library menu in the upper-left corner of the chain.
- Drag a component from the library onto a glowing empty slot. The component icon follows the pointer.

## 1.7.0

- Matched the buttons to the knobs with shaded faces and beveled edges.
- Added a thin shaded outline around the NAM and Cabinet IR file lists.

## 1.6.0

- Fixed Apple Silicon package verification by passing the VST3 binary to lipo before the architecture check.
- Added beveled knobs with continuous arcs and position marks in each block's color.
- Added a thin outline and hover glow to close and effect removal buttons.

## 1.5.0

- Remove an effect with the X in its upper-right corner. Removed the duplicate inspector button.
- Expanded the NAM and Cabinet IR file lists and added folder headings. Double-click a file to audition it.
- Replaced the model size menu with a Full/Lite toggle for switchable NAM captures.

## 1.4.0

- Double-click a neighboring NAM or impulse response in the inspector to audition it with the current block settings.
- Added Mix to all delays alongside Time and Feedback. Existing sessions retain their original delay balance.
- Corrected dry signal leakage when starting a fully wet reverb.

## 1.3.0

- Stabilized Cabinet IR output level across oversampling settings.
- Added square drawer rows and collapsible categories with icons. All categories start collapsed.
- Added an X to remove effects directly from the routing grid.

## 0.2.1

- Added 12 dB/octave high-pass and low-pass filters to Cabinet IR, initially off and 20 kHz respectively.
- Reduced occupied blocks to 105% of the empty outline size and switched routing and I/O to light grey.
- Smoothed text rendering and made newly loaded NAM captures start in Full mode.

## 0.2.0

- Added independent parallel forks to a single-row chain and preserved earlier multi-column routing on import.
- Replaced Cabinet IR mix with output level and linked the inspector to an on-block level knob.
- Embedded Montserrat, moved the gate to Utility and added a straight divider above the parameter panel.

## 0.1.6

- Updated NAM Core for A2 models and added Lite and Full selection for compatible captures.
- Added the version beside the name, smaller blocks and scalable controls.

## 0.1.5

- Added white empty outlines, colour-coded effect outlines and edge lighting.
- Centred block icons, removed grid labels and added a speaker for output.
- Combined the top controls into one row with two ten-segment peak meters.

## 0.1.4

- Added an Apple Silicon VST3 build and release package alongside Windows x64.
- Empty slots glow on hover. Active blocks keep their effect colour glow until bypassed.

## 0.1.3

- Added stereo and mono input selection and Off, 2x, 4x and 8x oversampling with host latency reporting.
- Added a dark theme, Segoe UI typography, a left effects drawer and a dismissible parameter panel.

## 0.1.2

- Fixed NAM model registration and added sample rate conversion, input gain and three-band EQ.
- Added overdrive level, fixed input and output peak meters and double-click bypass.

## 0.1.1

- Organized the block picker by category and added individual block icons. Time based effects also links to Delay and Reverb.
- Added flanger, tremolo, solid state and 1176-style compression, single-band parametric and ten-band graphic EQ.
- Added Tube Screamer, Klon and TS9-inspired drives, slapback and tape delays, and plate and room reverbs.
- Preserved existing session IDs, ping pong and phaser. New EQ parameters are saved with the session.
- Local and CI builds now test and package the VST3 and changelog in a timestamped versioned ZIP.

Named gear effects are algorithmic approximations. The plugin does not include third-party captures or impulse responses.

## 0.1.0

- Initial Windows VST3 with serial and parallel routing, fixed input and output gain, NAM captures, IR cabinets, gate, pitch, modulation, delays and reverb.
