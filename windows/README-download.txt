Frameception Windows preview
===========================

This is an experimental, unsigned window-capture preview. An earlier 2x
build submitted intermediate frames on the target laptop's integrated graphics.
The graphics-adapter selector defaults to the Windows default adapter, the
only selection shown to work so far; NVIDIA and others are opt-in. If a
selected adapter fails, the program retries on the Windows default and says
so in the console.

1. Extract all files from the downloaded ZIP into a folder.
2. Disable HDR for this SDR-only experiment and play an unprotected video
   in a normal, non-minimised window.
3. Double-click run-preview.cmd. In the picker, select a window, a graphics
   adapter, and a preview mode, then click Capture. Search by title or
   application, or click Refresh to update the list. Restore minimised windows
   before selecting them. The console prints the graphics adapter used.
4. Close the preview window to stop. The console remains open so you can
   read errors; press any key to close it.

The 2x modes use a simple, experimental GPU block matcher. Choose the
approximate source rate, 24 or 30 fps. The program samples compositor updates,
not decoded video frames, so it can skip or repeat source frames. Block edges,
ghosting, scene-cut artefacts, and added delay are possible. Original sampled
textures are kept separate from generated frames. Screen refresh can prevent
even pacing; late intermediates are skipped, and audio is not delayed or
synchronised by this program. The preview window title shows live output
attempts per second and dropped counts; the console prints cumulative
counters every two seconds. These are present attempts, not confirmed
display frames.

The program needs Windows 10 version 1903 or later, an interactive desktop,
and a Direct3D 11-capable graphics adapter. The GitHub build requests static
linking of the Visual C++ runtime; its behaviour on a clean computer has not
been verified. You do not need Visual Studio to run a successful build.

Optional open-svpflow probe: if you also downloaded the
open-svpflow-plugins artifact, extract its three DLLs beside
frameception_preview.exe (or into a subfolder named svp), then run:

  frameception_preview.exe --svp-probe

It feeds synthetic moving frames through the real open-svpflow C API and
prints latency/distinct-frame metrics. It does not capture a window.

For an optional timing trace, open the extracted folder in File Explorer,
type powershell in its address bar, and press Enter. Run:

  .\frameception_preview.exe --trace > capture_trace.csv

Select pass-through in the picker and close the preview normally when finished.
Tracing is not yet available for 2x mode.
The CSV is saved in the extracted folder and contains timestamps, dimensions,
and counters, not window titles. Review it before sharing. It does not measure
the time at which the screen displays each frame.

Window titles appear in the picker. Review screenshots or logs for private
information before sharing them. If Windows blocks the unsigned download,
report the warning; do not disable or bypass security protections.

Microsoft licence attribution is in LICENSE.microsoft.txt.
