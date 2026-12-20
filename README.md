# Riffbox

A stereo VST3 guitar processor with a serial chain with independent parallel forks.

Guitar amps are based on Neural Amp Modeler by Steven Atkinson (https://github.com/sdatkinson/neural-amp-modeler)

## Release packages

Download the ZIP for your platform from GitHub Releases. Each ZIP contains the complete `Riffbox.vst3` bundle, changelog and font license.

Publishing a GitHub Release builds its tag and attaches each platform's ZIP if that platform passes its tests. The workflow artifacts are `Riffbox-Windows-x64`, `Riffbox-macOS-arm64` and `Riffbox-Linux-x64`.

## Linux x86-64

Extract `Riffbox-<version>-Linux-x64.zip` and copy the entire `Riffbox.vst3` directory into `~/.vst3/`. Rescan VST3 plugins in your Linux DAW.

To build from source on Ubuntu 24.04, run these commands from the repository root.

    sudo apt-get update
    sudo apt-get install -y build-essential clang cmake git ninja-build pkg-config libasound2-dev libfontconfig1-dev libfreetype-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev xvfb xauth
    CC=clang CXX=clang++ bash build-linux.sh

The script requires CMake 3.24 or newer. It builds the Release VST3, runs the routing and editor tests, checks the module architecture and writes a ZIP to `build/linux-x64/packages/`. It uses Xvfb when no X display is available. Set `CMAKE_BUILD_PARALLEL_LEVEL=1` to reduce memory use on smaller machines.

## Apple Silicon build

On an Apple Silicon Mac with Xcode, Git and CMake 3.24 or newer, run `bash build-mac.sh`. The script builds the arm64 VST3 for macOS 12 or later, runs the tests, checks the architecture and verifies the ad hoc signature. The ZIP is in `build/mac-arm64/packages`. Extract it and copy the complete Riffbox.vst3 bundle into `~/Library/Audio/Plug-Ins/VST3/`.

The Mac build has no Developer ID signature or notarization, so macOS may block downloaded copies.

## Local Windows build

Use Windows PowerShell from this directory.

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1

After tests and packaging succeed, the script copies the selected build to `C:\Program Files\Common Files\VST3\Riffbox.vst3` and verifies the installed files. Close any DAW using Riffbox before building and run PowerShell as administrator if needed.

The script locates Visual Studio 2022 using vswhere, uses its bundled CMake and builds x64 Release by default. Pass -Configuration Debug for a debug build. Prerequisites are Git for Windows, Visual Studio 2022 Build Tools with Desktop development with C++, Windows SDK and C++ CMake tools. First configure fetches JUCE 8.0.6 and NeuralAmpModelerCore v0.6.2 with Eigen. Build products and dependency checkouts stay in build/local.

The script also builds RiffboxRoutingTest and runs CTest. It checks the parallel impulse response, channel isolation, gain staging, session round-trip and editor rendering. For a DAW scan, point the host at the VST3 directory below or copy the complete bundle to C:\Program Files\Common Files\VST3.

    build\local\Riffbox_artefacts\Release\VST3\Riffbox.vst3

## Strobe tuner

Click the tuning fork beside Stereo/Mono and play one note at a time. The tuner reads the clean input before effects and uses A4 = 440 Hz. The bars drift left when flat and right when sharp, slowing to a stop at the target. Green means within 3 cents, orange means more than 3 and up to 10 cents, and red means farther out.

The output starts muted each time the tuner opens. Clear **Mute** in the lower-left corner to listen while tuning. Close the popup with the X, the tuning fork or a click outside the card to restore normal output.

## Routing and editing

- Stereo is the default. Mono averages left and right before the chain. A single-channel host input feeds both sides at full level.
- Oversampling defaults to Off. Select 2x, 4x or 8x to run the chain at a higher rate. NAM captures still run at their own rate. Higher settings use more CPU and switching resets effect tails. Both selectors are saved with the session.
- Open the component library with the menu at the upper left of the chain. Expand a category and drag an effect onto an empty slot. The icon follows the pointer and the target glows mint. Dropping on an occupied slot leaves it unchanged. Clicking a library item fills the first empty slot unless you opened the drawer by clicking a specific slot.
- Click blank grid space or the panel's upper-right close button to dismiss the parameters.

- Drag the lower-right corner to scale the editor from 75% to 200%.
- Click a + to assign an effect. Drag an occupied slot to move it or swap with another block. To insert an existing block or a library effect, drop it on the mint line between blocks. Following effects shift right within the lane. Riffbox adds a column if needed.
- DRIVE includes ElHefe SD1 and MuchTone OCD with Drive, Tone and Level knobs. Clean Boost adds up to 24 dB of gain without clipping inside the pedal.
- The NAM and IR browsers remember their own last successfully loaded folders across sessions.
- Click the fork before a slot to split it into two parallel blocks. The branches receive the same input and rejoin at 50/50 immediately after the column. Empty branches pass dry audio. Click the fork again to put the two blocks in series, upper first. Earlier multi-column splits stay connected until collapsed.
- Cabinet IR is fully wet. Its high-pass defaults to 0 Hz (off) and its low-pass to 20 kHz. Double-click either cutoff knob to reset it. Drag its upper-left Level knob or use Level in the parameter panel. The range is mute at -60 dB through +18 dB, with 0 dB at unity. Old Mix settings retain the wet level and lose the dry contribution. A 0% mix loads bypassed.
- Input and Output stay fixed. Select either for its gain knob. Click the X in the upper-right corner of an effect to clear its slot. Select a block to edit or load files in the bottom inspector. Resize the window or scroll the inspector to reach hidden controls.
- Drag one .nam file onto a NAM block, or a WAV, AIFF or FLAC impulse onto a Cabinet IR block. The matching block glows mint. You can also drop the file on the block's open inspector.
- After loading a NAM or Cabinet IR, double-click a matching file under the current folder heading to audition it. The current file appears in mint. Load file sits above the browser. The adjacent panel shows NAM architecture, version and available capture details, or IR format, channels, sample rate, bit depth and length. Switching keeps gain, pan, EQ, filters and bypass settings. Each new NAM starts in Full mode.
- NAM Pan adjusts stereo balance after the model and EQ. Center preserves both channels at unity. Turning left attenuates the right channel and vice versa. Double-click to return to center.
- Every reverb and delay has Mix from 0% dry-only to 100% wet-only. Delays also have Time in milliseconds and Feedback in percent. Double-click delay Mix to restore the original 38% echo level. Above 38%, the dry signal fades as the echo gets louder.
- NAM accepts pedal, amplifier and full-rig .nam captures. For captures with selectable sizes, click the Full/Lite toggle below the model details to switch modes. Full is the default. Fixed-size models keep their native size. The selected mode is saved per block. Rate conversion is automatic. Gain feeds the model and Bass, Mid and Treble shape its output. Double-click an occupied block to toggle bypass. The fixed meters show peak dBFS across both channels. Cabinet accepts mono or stereo WAV, AIFF or FLAC impulses up to one million frames. Sessions store absolute file paths. Missing or incompatible files pass audio through and show a warning when selected.

## Hall delays

Under **DELAY**, choose **Hall Delay** for clear repeats with a stereo hall tail or **Mind Hall Delay** for a longer, darker tail with gentle modulation. Time and Feedback control the repeats. Space blends the repeats into the hall, from pure delay at 0% to only the reverberated echoes at 100%. Mix controls the overall effect level.

## Parametric EQ

Open **EQ → Parametric** to adjust four stereo bands. Click **Expand** for a larger graph with 3 dB grid lines or **Collapse** to see the chain again. Each band has a bell, low shelf or high shelf shape. Drag a numbered point to adjust frequency and gain, or turn the knobs below the graph. Scroll over a numbered point to change Q. Double-click a knob to reset it.

High-pass removes bass below the selected frequency. Low-pass removes treble above it. Both start off. Click the power symbol to switch a section on or off. Moving a control turns its section on. Each cut has its own 12, 24, 36 or 48 dB/octave slope with a −3 dB cutoff.

Older single-band sessions open in the first band. The earlier 2.2 preview imports the first four bell or shelf bands and the first high-pass and low-pass as static stereo filters. Dynamics, channel routing and additional bands are omitted.

## Limits

Editor controls have no DAW automation. Spring and shimmer use short reflections and octave layering respectively. Pitch uses overlapping delay taps. Edits may click or reset tails. Start monitoring at low volume. Review JUCE licensing and capture redistribution rights before distribution.
