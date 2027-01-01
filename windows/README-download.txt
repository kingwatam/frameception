Frameception Windows preview
===========================

This is an experimental, unsigned window-capture preview. It does not
interpolate frames. Windows capture and the download have not yet been
tested on the target laptop.

1. Extract all files from the downloaded ZIP into a folder.
2. Disable HDR for this SDR-only experiment and play an unprotected video
   in a normal, non-minimised window.
3. Double-click run-preview.cmd. Type the number of the window to capture,
   then press Enter. Enter 0 to cancel.
4. Close the preview window to stop. The console remains open so you can
   read errors; press any key to close it.

The program needs Windows 10 version 1903 or later, an interactive desktop,
and a Direct3D 11-capable graphics adapter. The GitHub build requests static
linking of the Visual C++ runtime; its behaviour on a clean computer has not
been verified. You do not need Visual Studio to run a successful build.

The console displays window titles. Review screenshots or logs for private
information before sharing them. If Windows blocks the unsigned download,
report the warning; do not disable or bypass security protections.

Microsoft licence attribution is in LICENSE.microsoft.txt.
