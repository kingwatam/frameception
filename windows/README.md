# Windows pass-through preview

This is an experimental prototype. The user reported that an earlier build
displayed a pass-through preview on the target laptop. The newer window picker
and 2x mode have run on a laptop using integrated graphics, according to the
console log. A newer graphics-adapter selector needs testing. The program
captures one window using Windows Graphics Capture (WGC) and displays a Direct3D
11 preview. There is no audio processing, super-resolution, or fullscreen
overlay. No supplied SVPflow or NeuralScreen DLL is used.

## Requirements

- Windows 10 version 1903 or later, with an interactive desktop.
- A D3D11-capable graphics adapter and an enabled WGC implementation.
- Visual Studio 2022 C++ tools, CMake 3.20 or later, and a Windows SDK with
  C++/WinRT projection headers. The exact installed versions have not been
  tested. A hybrid laptop may capture on a different adapter to the NVIDIA
  GPU; the program prints the selected adapter.

Do not download or install anything automatically. Inspect the source and
build configuration before building. No administrator privileges are needed.

## Build and run

The repository also has a manually triggered GitHub Actions build. Its
download includes `run-preview.cmd` and does not require a local compiler.
See the [project README](../README.md#windows-build-on-github). The 2x
prototype compiled in GitHub Actions; it still needs a laptop test.

From the project root, with the required tools already installed:

```powershell
cmake -S windows -B build/preview -G "Visual Studio 17 2022" -A x64
cmake --build build/preview --config Release
.\build\preview\Release\frameception_preview.exe
```

Choose a visible, unprotected window and preview mode, then click **Capture**.
Use the search box or **Refresh** when needed. The scrollable list includes
visible top-level windows without titles, labelled with the application name
or process ID. Restore minimised windows before selecting them. Hidden windows
and individual browser tabs may not appear, and appearing in the list does not
guarantee that a window can be captured. The list excludes windows owned by
the preview process. Close the preview window to stop capture.

The graphics-adapter selector defaults to the Windows default adapter, the
only selection shown to work on this laptop so far. NVIDIA and other hardware
adapters are opt-in choices. If a selected adapter fails, the program logs the
error and retries on the Windows default. The console prints the adapter
actually used and a line for each setup stage, so a failure names the stage.

The picker shows window titles locally; the program does not write them to a
file or send them over the network. A separate console remains open for
diagnostics. Windows normally draws a coloured capture indicator around the
captured window; the prototype does not disable it.

## Experimental 2x mode

The 24 fps and 30 fps modes estimate block motion on the GPU, then attempt to
display a captured original followed by a warped intermediate. They retain two
owned input textures and do not write generated pixels into those originals.
An uncertain block repeats the previous image rather than extrapolating it.
This is an early block-matching experiment, not NVIDIA FRUC, SVPflow, or a
neural model. A user log shows that its shaders initialised and intermediate
present attempts were submitted on integrated graphics. Actual display rate,
picture quality, and behaviour on the NVIDIA GPU remain unverified.

The selected input rate samples WGC compositor updates; it does not recover the
player's decoded-frame timestamps. Unique source frames can be missed and
repeated frames can be selected. Fast motion, occlusions, and scene cuts can
produce artefacts. Interpolation needs a later capture and adds video delay;
the source player's audio is untouched. The `Present` attempts do not guarantee
an actual doubled display rate. In particular, 48 fps cannot be evenly
presented on a fixed 60 Hz display. Use pass-through if the prototype fails.
The prototype aims to present the intermediate halfway through the selected
input interval and skips it if it is too late. The preview window title shows
live statistics, updated about once a second: output present attempts per
second, cumulative late intermediate skips (2x mode), and the cumulative
dropped total (superseded, resize, minimised, and rate-skipped frames).
These are present
attempts, not frames confirmed as displayed. The console prints cumulative
counters every two seconds.

## open-svpflow probe

`frameception_preview.exe --svp-probe [plugin-dir]` tests the open-svpflow
C API without capture: synthetic 640x360 frames move at 30 fps (CPU YUV420,
GPU off) into a ring buffer, and the probe pulls twice as many output frames
through `osvp_get_frame_step`, reporting distinct outputs and latency. It
loads `open_svpflow.dll` from the given directory, else beside the
executable, else in a `svp` subfolder; `svpflow1_vs.dll` and
`svpflow2_vs.dll` must be in the same folder. Build those DLLs with the
workflow template at `open-svpflow.workflow.yml` (copy it to
`.github/workflows/open-svpflow.yml`), then extract the
`open-svpflow-plugins` artifact beside the preview executable. `PROBE OK`
means the indexed pull model sustained bounded live latency in this test;
it does not yet prove WGC capture integration, 1080p performance, or GPU
mode. Paste the probe output (it contains no window titles) to report.

For an optional timing trace, select **Pass-through** in the picker:

```powershell
.\build\preview\Release\frameception_preview.exe --trace > capture_trace.csv
python tools\capture_trace.py capture_trace.csv
```

The CSV contains timing, dimensions, and counters, not window titles. Review
screenshots and logs before sharing them. Tracing and console output can
affect performance, so compare with tracing disabled as well. The analyser
summarises compositor-to-receipt time, present-call duration, attempt pacing,
and sequence gaps. Receipt is recorded after draining the frame pool. The
trace does not establish source-video cadence, actual scan-out, or end-to-end
latency; its sequence-gap and superseded counts overlap.

## First experiment

1. Disable HDR for this SDR-only experiment. Play an unprotected test video in
   a normal, non-minimised window and choose it from the list.
2. Confirm that the preview shows the intended window and does not contain
   itself. Check whether the player uses a protected or hardware-overlay path
   if the result is black; do not attempt to bypass protection.
3. Observe the printed adapter, capture sizes, acquisition counts, and present
   status. The preview uses a two-frame capture pool and drops older frames if
   it falls behind. The counters cannot reveal every frame dropped upstream.
4. Resize, minimise and restore the source, minimise and restore the preview,
   and close each window. Report errors, freezes, colour differences, and any
   recursion. Rapid resize, device loss, and restoration after a static source
   are not yet validated.
5. If tracing, retain a short trace and compare the source frame counter with
   the output. Do not interpret `Present` return or the trace summary as
   actual scan-out time or end-to-end playback latency.

The preview holds its last image if the source produces no new frame. The WGC
timestamp represents compositor timing, not the media player's source
timestamp. Scaling, Windows colour management, capture, and display may change
the original decoded image. The window does not resize independently of the
capture, and HDR, protected content, exclusive fullscreen, cursor behaviour,
and multi-monitor transitions are not supported or verified.

The preview's interop and frame-copy pattern is adapted from Microsoft's
MIT-licensed
[ScreenCaptureforHWND sample](https://github.com/microsoft/Windows.UI.Composition-Win32-Samples/tree/ee50e2ea137dcef7b82ba504eff7435e5ebf5294/cpp/ScreenCaptureforHWND).
See [LICENSE.microsoft.txt](LICENSE.microsoft.txt).
