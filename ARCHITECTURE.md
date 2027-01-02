# Architecture

## Direction, not a commitment

Keep the working single-process Windows Graphics Capture (WGC) + Direct3D 11
(D3D11) path. Keep the original source texture separate from any processed
result. NeuralScreen is a reference for concepts only (see `RESEARCH.md`):
its code is PolyForm Strict and must not be copied or adapted, and its
two-process Python-plus-native-worker, D3D11-to-D3D12 design is not adopted.
There is no current requirement for process isolation or D3D12.

The intended stages are capture, timestamped bounded buffering, optional
cadence and scene analysis, interpolation, scheduling, and presentation.
Keep those boundaries concrete in the existing loop; add a backend interface
only when a second real backend forces one, so CPU-YUV and GPU-texture
backends are not forced into a single invented abstraction. Super-resolution
is optional and outside the first backend experiment.

The next backend experiment is open-svpflow (Apache-2.0) through its C API,
using plugin DLLs built from a pinned source revision, not the supplied
SVP DLLs and not a user-downloaded folder of unreviewed binaries. The user
has confirmed open-svpflow's quality is acceptable via 64-bit PotPlayer +
AviSynth+; that does not prove the C API sustains bounded live capture.
Its indexed, fixed-rate, CPU-planar-YUV pull model needs a small feasibility
probe first: a constant-frame-rate ring buffer feeding `osvp_get_frame_step`
from a dedicated pull thread, with underrun duplicating the last frame.
If that cannot sustain bounded latency, reassess (chunked clips, direct Rust
core use, or the author's interpolini pattern) before adding workarounds.

The existing D3D11 block-matching 2x path remains a temporary experiment.
It owns two sampled input textures, writes generated pixels only to the swap
chain, and rate-limits compositor updates using a user-selected 24 or 30 fps.
Sampling is not decoded-frame detection: source frames can be missed or
repeated. Its visual quality and NVIDIA-adapter behaviour are unverified, and
the user could not see a clear improvement over pass-through. Do not invest
further in it until the open-svpflow probe gives a comparison point.

DLSS Unlocked is not a backend route for this project (see `RESEARCH.md` and
`SECURITY.md`): it only operates inside a cooperative DX12 game that already
calls DLSS, using patched NVIDIA binaries from unpinned file hosts.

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
- Borrow these NeuralScreen concepts independently, without its code: a
  bounded presenter queue that drops late or superseded work instead of
  blocking capture; still-frame holding and scene-cut history resets;
  in-place resize and re-targeting; and a small synthetic-frame capability
  probe whose create result gates a backend, with explicit unsupported
  failures rather than silent pass-through. The current loop is
  single-threaded and blocks in the 2x midpoint wait, so a presenter thread
  is the first structural change worth making once a backend is feasible.
- On this hybrid laptop, capture, processing, and presentation adapters must
  be identified explicitly. A cross-adapter copy can erase any GPU gain, and
  a silent fallback to the Windows-default adapter hides that case.

## MVP host shape

The capture/processing/presentation loop is the part worth borrowing from
NeuralScreen, reduced to one process: a capture thread feeding a bounded,
timestamped queue; a backend pull thread (the open-svpflow C API blocks
by design, so it must never run on the capture or UI thread); and a
presenter that owns the swap chain and drops late work. Presentation starts
as the existing separate preview window and becomes a target-aligned
overlay only after a backend is proven, because the overlay inherits every
resize, minimise, and feedback problem at once. The host stays C++ for now
(see `RESEARCH.md` round 2); a Rust shim is revisited only for a direct
`svpflow-core` route.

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
