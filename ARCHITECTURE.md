# Architecture

## Direction, not a commitment

Start with Windows Graphics Capture (WGC) of a user-selected, unprotected
window and a Direct3D 11 (D3D11) preview. Keep the original source texture
separate from any processed result. Once pass-through works, compare a
documented NVIDIA frame-rate conversion (FRUC) backend and an independent
SVP-like backend. These are experiments, not model selections.

The intended stages are capture, timestamped bounded buffering, optional
cadence and scene analysis, interpolation, scheduling, and presentation.
Input, output, and backend boundaries should stay separate without a plugin
framework. Super-resolution is optional and outside the first experiment.

An experimental 2x backend now uses D3D11 block matching and warping. It owns
two sampled input textures, writes generated pixels only to the swap chain,
and rate-limits compositor updates using a user-selected 24 or 30 fps.
Sampling is not decoded-frame detection: source frames can be missed or
repeated. The backend, its shader, timing, and visual quality have not yet
been verified on Windows. It is a temporary experiment, not a replacement
for the planned comparison with FRUC and other methods. It attempts midpoint
pacing with a waitable timer and skips late intermediates; it does not measure
display scan-out or guarantee even presentation.

## Capture and lifetime

- Use a window-only picker for the first test. Capture a window, not our own
  preview. A monitor capture needs separate feedback prevention; Microsoft
  documents `WDA_EXCLUDEFROMCAPTURE` for a top-level window owned by our
  process on Windows 10 version 2004 or later. Check the return value and test
  the actual capture path; it is not a security boundary.
- WGC supplies a D3D11 surface, `ContentSize`, and a compositor timestamp
  derived from QueryPerformanceCounter (QPC). This is **not** the player's
  decoded frame timestamp. Record a separate local monotonic receipt timestamp.
- Microsoft warns not to retain a frame-pool surface after its frame is
  returned. If a consumer outlives the callback, copy into an owned texture
  and establish GPU completion and ownership explicitly. Avoid assuming that
  reference counting alone makes an in-flight GPU copy safe.
- Recreate size-dependent resources on resize or device loss. Minimise,
  closure, exclusive fullscreen, protected content, hybrid graphics, and
  occlusion each need testing. Do not attempt to defeat protected capture.

Microsoft's [capture documentation](https://learn.microsoft.com/en-us/windows/apps/develop/media-authoring-processing/screen-capture)
and [window interop API](https://learn.microsoft.com/en-us/windows/win32/api/windows.graphics.capture.interop/nf-windows-graphics-capture-interop-igraphicscaptureiteminterop-createforwindow)
are the primary interface references. Its MIT-licensed
[Win32 capture sample](https://github.com/microsoft/Windows.UI.Composition-Win32-Samples/tree/ee50e2ea137dcef7b82ba504eff7435e5ebf5294/cpp/ScreenCaptureforHWND)
captures to a swap chain; its `SimpleCapture.cpp` was inspected, not built.

## Timing and presentation

- Preserve source order and original pixel values at the captured-texture
  boundary. Capture, colour management, scaling, compositor, and display can
  already have changed the decoded pixels. Do not promise bit-exact decoded
  output from a screen capture.
- Capture events and new decoded video frames are different things. Cursor,
  window chrome, subtitles, repeated film frames, noise, and compositor
  timing complicate duplicate detection. Exact equality is insufficient for
  general cadence recovery; retain an uncertain state rather than fabricate
  a source frame rate.
- Interpolating between two frames requires the later frame. An overlay that
  cannot control the player's audio cannot guarantee audio synchronisation.
  Measure the video delay and investigate a supported audio offset separately.
- Display refresh limits presentation. For example, exact 48 fps cannot be
  shown at an even cadence on a fixed 60 Hz display; exact 72 fps cannot be
  shown as 72 distinct frames on it. A compatible refresh rate or working
  variable refresh rate may help. Check actual modes, fractional rates, and
  the output path rather than changing the display mode automatically.
- Count capture, delivery, queue drops, expired frames, repeated originals,
  generated frames, actual presents, late frames, and backend substitutions
  separately. Use a DXGI frame-latency waitable object where appropriate and
  validate actual presentation timing instead of treating `Present` calls as
  physical scan-outs.

## First Windows experiment

1. Confirm OS build, graphics adapters, display mode, and the available build
   tools with `scripts/windows_environment.ps1`. Do not install or elevate
   anything automatically.
2. Build the native capture/preview prototype in `windows/` locally or with
   GitHub Actions. It uses a separate preview window, a two-frame capture
   pool, SDR BGRA, and no interpolation or super-resolution. Its local picker
   lists visible windows rather than monitors. An earlier build displayed a
   preview on the target laptop, according to the user; the new picker needs
   testing.
3. Capture a test window with a visible frame counter. Log frame-pool
   timestamps, receipt times, sizes, queue drops, present attempts, errors,
   and the selected adapter. Verify colour patches and a 1:1 pixel comparison
   in a controlled SDR case where practical.
4. Exercise stop, resize, minimise, restore, target close, and capture loss.
   Confirm that the preview is not fed back into capture. Measure frame pacing,
   latency, CPU/GPU usage, and memory over a sustained run before adding a
   backend. A second monitor, fullscreen overlay, and audio offset are later
   tests, not assumptions.

The Python `LatestFrameBuffer` models a latest-frame queue with independent
capture and receipt timestamps. It drops stale or superseded frames and
rejects frames from a previous capture generation. It does not manage GPU
fences, estimate cadence, synchronise audio, or schedule output.
