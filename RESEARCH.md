# Research notes

Inspected on 01/01/2027. Source code findings are static observations;
performance numbers from project authors or vendors are labelled as reported.
Nothing here is an independent GPU or visual-quality result.

## Feasibility

A selected-window capture, GPU rendering, and interpolation pipeline is
plausible on Windows. Microsoft documents WGC and D3D11 capture, and NVIDIA
documents a video-oriented frame-rate conversion API for supported Turing
GPUs. This establishes interfaces, not real-time performance, picture quality,
or satisfactory audio synchronisation on the target laptop.

### Supplied SVPflow and AviSynth

The supplied scripts use `SVSuper`, `SVAnalyse`, and `SVSmoothFps`. The
AviSynth generator obtains frames from player-provided source filters,
converts to YV12, and configures prefetching. The VapourSynth script keeps
separate input, processed, and 8-bit analysis clips. Their existence does
not demonstrate a live screen-capture source.

The standalone DLL attachments first supplied are x86 AviSynth plugins. The
separately supplied x64 DLLs are versions 4.3.0.156 and 4.3.0.160, and
exactly match the x64 copies inside the supplied ZIP. Flow2 contains NVOF
references. The [vendor changelog](https://www.svp-team.com/news/) dates
4.3.0.160 to 29/03/2019, 4.3.0.161 to 24/04/2019, and 4.3.0.168 to
28/07/2019. Version 161 fixed NVOF vector-alignment and initialisation issues;
165 changed masking and introduced a Windows/macOS Manager requirement.
The supplied files' timestamps and version metadata are not authenticated.
See [SECURITY.md](SECURITY.md) for hashes and the decision not to execute them.

The [AviSynth+ source-filter SDK](https://avisynthplus.readthedocs.io/en/latest/avisynthdoc/FilterSDK/GradientMask.html)
shows that a source can implement indexed `GetFrame(n)`. A capture-backed
source is technically possible, but live push-based acquisition must serve
repeated, concurrent, out-of-order, and future indexed requests while
bounding memory and wait time. Prefetch can demand frames that do not yet
exist. An AviSynth+ host and the plugins also need matching architecture,
versions, and licences. Converting captured BGRA to YV12 and back may cost
time and alter pixels; retain an original-texture path and measure the actual
copies. A VapourSynth host has similar indexed-frame and lifetime questions.

The official [SVPflow page](https://www.svp-team.com/wiki/Manual:SVPflow)
documents version 4.3.0.168 and says SVP Manager must run on Windows/macOS.
That statement must not be projected onto every older release. A legitimate
older release might behave differently; we have not established trustworthy
provenance, permission, or runtime behaviour for these copies.

### Open SVP-like implementation

[open-svpflow](https://github.com/Z1xus/open-svpflow/tree/badc0de43f58be9468edc98631fef612edfbab27)
is an Apache-2.0-labelled Rust reimplementation of SVPflow. The author
reports output parity in tested modes and speedups on their own benchmark;
neither has been independently reproduced here.

The inspected [C header](https://github.com/Z1xus/open-svpflow/blob/badc0de43f58be9468edc98631fef612edfbab27/crates/svpflow-capi/include/open_svpflow.h)
exposes a standalone host interface: a planar YUV indexed read callback,
`osvp_smooth_fps`, and indexed output frames. This is a promising way to
evaluate SVP-like processing without installing AviSynth or VapourSynth.
However:

- The [host implementation](https://github.com/Z1xus/open-svpflow/blob/badc0de43f58be9468edc98631fef612edfbab27/crates/svpflow-capi/src/host.rs#L1186-L1227)
  still loads `svpflow1_vs` and `svpflow2_vs` plugin libraries. They are not
  the supplied AviSynth-only binaries. A secure, explicit plugin path and
  source/build provenance are required.
- The interface accepts CPU-addressable planar data and fixed nominal rate
  and frame count. It does not expose a D3D11 texture input in that header.
  A live capture bridge, conversion, GPU transfers, and variable-rate
  behaviour must be evaluated.
- [Output requests](https://github.com/Z1xus/open-svpflow/blob/badc0de43f58be9468edc98631fef612edfbab27/crates/svpflow-capi/src/lib.rs#L814-L861)
  can prefetch; the source host can fill gaps in indexed requests and cache
  frames. A `step=0` call appears to disable that output-level prefetch in
  this revision, but the full dependency graph still needs testing. Do not
  assume bounded live latency.
- Its Cargo file specifies Rust 1.89, which is not installed in this sandbox.
  Licence labelling is not a substitute for a provenance review.

Do not assume a direct C interface is faster than a frameserver. Measure both
against the same input, including conversion and synchronisation.

## NVIDIA paths

### FRUC and optical flow

NVIDIA's [FRUC guide](https://docs.nvidia.com/video-technologies/optical-flow-sdk/nvfruc-programming-guide/index.html)
describes interpolation of ordinary video frames using hardware optical flow
and CUDA. It supports Turing GPUs with optical-flow hardware and offers a
D3D11 shared-resource path. The host registers resources and must handle
fences or keyed-mutex synchronisation. FRUC caches the preceding input, so
reset and discontinuity handling need a specific design. It can return a
repeated frame when its quality criterion is not met; the output flag must be
counted in smoothness comparisons.

NVIDIA reports 12.01 ms per generated 1080p frame on a desktop RTX 2080 Ti
using the FRUC sample with NV12 CUDA input and specified clocks
([application note](https://docs.nvidia.com/video-technologies/optical-flow-sdk/nvofa-application-note/index.html#nvoffruc-performance)).
This is not a laptop or end-to-end result and does not establish quality.
The SDK is proprietary and subject to the licence in `SECURITY.md`.

The same application note says Turing supports a native 4×4 vector grid and
external hints, but not native 2×2/1×1 grids, hardware cost, or optical-flow
ROI. Software refinement remains possible. Flow vectors alone do not solve
occlusions or missing pixels. The target GPU and current driver need an
actual capability query.

### DLSS, RTX Video, and video effects

- [NVIDIA's support matrix](https://www.nvidia.com/en-us/geforce/technologies/dlss)
  lists DLSS Super Resolution on RTX 20, 30, 40, and 50, while DLSS Frame
  Generation is listed for RTX 40/50 and Dynamic Multi Frame Generation for
  RTX 50. [DLSS 4.5 guidance](https://www.nvidia.com/en-us/geforce/news/dlss-4-5-super-resolution-available-now/)
  says the newer SR model supports RTX 20 but may cost more there because it
  lacks native FP8. This is supported use in integrated applications, not
  evidence of a generic screen-video SR interface.
- [RTX Video SDK](https://developer.nvidia.com/rtx-video-sdk/getting-started)
  documents video super-resolution and lists RTX 20 or newer. It is a
  separate optional video path, not a reason to modify originals by default.
- NVIDIA's newer [Video Effects frame-generation filter](https://docs.nvidia.com/maxine/vfx/latest/Filters/VideoFrameGeneration.html)
  explicitly supports Ada/Blackwell on Windows x86-64, not Turing. This is
  distinct from the Turing-capable optical-flow FRUC library. The VFX
  [performance table](https://docs.nvidia.com/maxine/vfx/latest/WindowsVFXSDK/PerformanceReference.html)
  also marks its frame generation unsupported on RTX 2060 and RTX 3080.
- [DLSS Unlocked](https://github.com/ShyVortex/dlss-unlocked/tree/821f8eb02246ca1eb7eb9c3be509c6d6a8c8749c)
  exists, but this repository is primarily packaging, installer, and config
  source around several external components. Its installer names NVIDIA,
  AMD FidelityFX, and Intel XeSS paths. Some paths substitute other frame
  generators; the project also claims unofficial native NVIDIA paths.
  Neither a wrapper nor that claim proves official Turing support or usable
  arbitrary-video interpolation. We inspected text only, not modified DLLs;
  upstream implementation and claims remain unaudited.

## NeuralScreen source audit

Revision [`0e236d4dfb93ac59e93eb2955af8326ffea2683f`](https://github.com/perseval-BLR/NeuralScreen/tree/0e236d4dfb93ac59e93eb2955af8326ffea2683f)
was inspected as source, not run. Its licence is restrictive; its code and
bundled runtimes are not project dependencies.

- The native worker supports Desktop Duplication for a monitor and WGC
  `CreateForWindow` for a selected window. WGC uses a two-frame pool and an
  arrival event, drains stale queued captures, records `SystemRelativeTime`,
  and recreates the pool for resize. The Python path can use DXcam with a GDI
  fallback. See [capture code](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/native/dlss5-feed-host64.cpp#L6103-L6205)
  and [frame retrieval](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/native/dlss5-feed-host64.cpp#L6279-L6394).
- Its native path copies capture to a shared D3D11 texture, opens that
  resource in D3D12, synchronises with shared fences, then swizzles to a
  separate texture. The default waits for the capture copy on the CPU; an
  optional GPU-side wait exists. Downsampled luminance can be read back for
  CPU optical-flow guides. This is GPU-resident colour processing, not
  zero-copy. Hybrid laptop adapter selection is a stated concern.
  [Source](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/native/dlss5-feed-host64.cpp#L5494-L5722).
- The frame-generation path creates an NVIDIA NGX feature using estimated
  motion and a flat depth plane. A separate presenter thread has three
  bounded slots, estimates cadence from capture times, drops superseded or
  late work, and uses a swap-chain waitable object. It distinguishes capture
  freshness from no new update; that does not establish recovery of identical
  decoded movie frames from display-rate capture.
  [Source](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/native/frame_generation.inl#L41-L95)
  and [scheduler](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/native/frame_generation.inl#L401-L465).
- Its native code says its neural renderer is same-resolution enhancement;
  its advertised upscale mode is a downscale/enhance/upscale composite, not
  proof of a native arbitrary-video DLSS SR model. When enhancement is
  enabled, the real frame sent to generation/presentation can already have
  been processed. Its own compatibility table reports RTX 20 as a known
  failure for both its neural rendering and its frame generation.
  [Source](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/native/dlss5-feed-host64.cpp#L1597-L1621)
  and [compatibility](https://github.com/perseval-BLR/NeuralScreen/blob/0e236d4dfb93ac59e93eb2955af8326ffea2683f/README.md#what-you-need).

These observations support trying the simpler single-device D3D11 path first,
not reproducing NeuralScreen's multiprocess NR, overlays, recording, or
D3D11/D3D12 bridge before they are needed.

## Neural candidates

- [Practical-RIFE](https://github.com/hzwer/Practical-RIFE/tree/0ad9b77d61b63121219e605f0c00649ad05aeab0):
  the reported 4.18 LPIPS ranking and benchmark script are real upstream
  claims, with limited sampled CPU conditions described in `BENCHMARKS.md`.
  The cause of the ranking remains unknown.
- [Open-Frame-gen](https://github.com/Deadly-pro/Open-Frame-gen/tree/4b2589c12ffa98576a0ff534865b29ee063a9ad8):
  inspected `src/nano.py`, its C++ capture/inference path, and benchmark.
  Nano predicts one two-channel motion field and a blend mask, warps both
  inputs, and blends. Its Python `infer_tensor(..., t=...)` does not use
  the `t` argument; arbitrary timesteps in that entry point are not proven.
  The C++ path uses D3D11 duplication, CUDA interop, device-to-device copies,
  conversion kernels, and stream synchronisation, rather than no copies.
  The authors now report v18 weights, 105 model-only 1080p fps on an RTX
  3050 laptop, and v17 as close to a simple blend. Their Nano FP16/CUDA
  Graph vs RIFE FP32/no-graph timing is not an equal-speed comparison.
  They also report v18's 300 high-change-case PSNR 27.13 versus RIFE 4.25
  at 29.74, but define high change by grey-level difference, not ground-truth
  optical-flow magnitude. The current C++ app and TensorRT model are reported
  untested on Windows. These are upstream claims, not our results.
- [NeoRIFE, now NeonRIFE](https://github.com/CyanKe/neo-rife/tree/195c4440d17c0829c3f985d908cf75a8a5453a6e):
  the early [v0.1 report](https://github.com/CyanKe/neo-rife/blob/e9bf75b5b63b19128fc15ed6eb739522ee7cbe58/README.md)
  claims 13.2× versus vs-mlrt on RTX 2060 but gives no absolute timing or
  complete equivalent test conditions for that row. The later author report
  claims 6.28 ms for RIFE 4.26 and 11.17 ms for 4.18 at 1080p on a 110 W
  RTX 2060 laptop, including one encode plus synthesis with feature reuse.
  This is not end-to-end playback. Its default mipmap optimisation changes
  computation and the authors report thin-line parity problems in synthetic
  tests. The current source includes a restricted pickle reader and a
  SafeTensors reader; neither has been security-audited here.
- [ATM-VFI](https://github.com/Gancheekim/ATM-VFI/tree/1cb7982cad6f7301bd02a7b8bf02747a5ee35acd)
  exists and reports an 11.98 M parameter Lite model. Its suitability for
  real-time 1080p on this GPU is unverified.
- [SG-RIFE](https://arxiv.org/abs/2512.18241) and
  [ANVIL](https://arxiv.org/abs/2603.26835) are real papers. SG-RIFE adds
  semantic features; its target-GPU performance is unverified. ANVIL uses
  decoder motion vectors on an Android/H.264 path, which is unavailable to
  an ordinary desktop capture unless a separate decoder integration supplies
  them. Its reported mobile performance is not a Windows benchmark.

EMA-VFI, AMT, GIMM-VFI, VFIMamba, NVIDIA decoder-vector access, and
multi-frame or hybrid methods remain to be audited. No candidate has been
selected as the final engine.

## Revised-direction reassessment (02/01/2027)

Re-checked at current `main` heads with licence texts, plus an independent
consult review. Findings below are from fetched source/docs; nothing was
cloned, built, or executed for this audit.

### open-svpflow: usable, but the C API is a plugin host, not a standalone library

- Apache-2.0 confirmed (root `LICENSE`, every crate). The Rust crates
  `svpflow1` (Super/Analyse) and `svpflow2` (SmoothFps, GPU/NVOF paths) are
  the author's own reimplementation; `svpflow-core` is shared support code.
- The C API in `crates/svpflow-capi` does **not** link those crates directly.
  Its host (`src/host.rs`) loads `svpflow1_vs` and `svpflow2_vs` DLLs with
  `libloading` from `osvp_create(plugin_dir)` (or the search path), registers
  them through an internal VapourSynth-3-style host, and never unloads them.
  A usable C-API deployment is therefore three DLLs together:
  `open_svpflow.dll` plus the two plugin DLLs, built from this source.
- Build requirements are material: edition 2024, `rust-version = 1.89`, and
  `rust-toolchain.toml` pins `nightly-2026-12-16`. The Windows build is
  `cargo build --release -p svpflow1 -p svpflow2 -p svpflow-capi` (CI adds
  `x86-64-v3`, static CRT, LTO). Pin a commit, record hashes, and build in
  our own CI rather than trusting release binaries; a caller-supplied plugin
  directory is not a trust boundary, since loading a DLL is code execution.
- The boundary is CPU planar YUV (420/444, 8/10/16-bit) through an indexed
  `osvp_read` callback, with a fixed `fps_num/fps_den` and `num_frames` at
  clip creation. There is no D3D11 texture input. Requests are clamped to
  `[0, num_frames-1]`; a failed read fails the frame; there is no gap or
  drop handling in capi, so the host must resample irregular WGC timestamps
  onto a constant-rate grid and duplicate the last frame on underrun.
  `osvp_get_frame_step` only drives prefetch; call it sequentially from a
  dedicated pull thread, never from the capture callback. Algorithmic
  lookahead is about one source frame (sometimes two), so bounded latency
  is plausible but unproven. Chunked clips (recreate every few seconds) are
  the fallback if a huge declared frame count misbehaves.
- The author's `interpolini` is the best reference for this exact pattern:
  it `libloading`-loads `open_svpflow.dll` and wraps `osvp_source` with a
  ring-buffer reader. It is GPL-3.0, so reimplement the pattern, do not copy
  its wrapper. `smoothie-rs` is likewise GPL-3.0 and offline-only.
- The user's successful PotPlayer + AviSynth+ test is valuable evidence
  about output quality in a frameserver. It is not evidence about the
  C-API live-capture path, measured copies, or latency. Do not assume a
  direct C interface beats a frameserver until both are measured.

### NeuralScreen: concepts yes, code and architecture no

- Licence re-confirmed: PolyForm Strict 1.0.0. Noncommercial use is allowed;
  copying, modifying, distributing, or building new works requires the
  author's permission. Bundled `nvngx_dlssnr.dll` / `nvngx_dlssg.dll` are
  NVIDIA property, outside that licence (its notices identify one NR build
  as leaked/non-public). Independent implementation from concepts is the
  only usable route without permission.
- Actual design: two processes (Python client for settings, guides, menu;
  native C++ worker owning D3D12, capture, NGX, and the overlay window),
  talking over a stdin/stdout binary protocol. Capture is Desktop
  Duplication for a monitor or WGC `CreateForWindow` for one window, both
  handed downstream as `ID3D11Texture2D`, then a cross-device shared texture
  plus shared fence into D3D12. The worker presents into its own borderless
  topmost overlay; a separate Python HUD layer takes input only while the
  menu is open. Window mode relies on WGC not seeing the overlay, while
  fullscreen mode needs `WDA_EXCLUDEFROMCAPTURE`, whose side effect is that
  external capture needs Spout2.
- Frame generation feeds estimated motion (NVOFA by default, CPU DIS
  fallback) and a flat depth plane into NGX, so its quality ceiling without
  engine depth/motion is inherent. Its README compatibility table still
  reports RTX 20 as a known failure for both neural rendering and frame
  generation, and RTX 30 frame generation as a known failure below Ada.
- Worth adopting as ideas (already noted in `ARCHITECTURE.md`): bounded
  presenter queue dropping late work, still-hold and scene-cut resets,
  in-place resize/re-target, and a synthetic-frame capability probe that
  gates backends on an explicit create result. Its process split, D3D12
  ownership, and shared-texture bridge solve problems we do not yet have;
  adopting them now would be premature complexity, and on this hybrid
  laptop the adapter question matters more than the API choice.

### DLSS Unlocked: not a route to video interpolation on this hardware

- It is a packaging/installer repo around OptiScaler and companions. It
  installs a proxy DLL (`dxgi.dll` / `version.dll` / `winmm.dll`) plus
  `OptiScaler.ini` and patched `nvngx_dlssnr.dll` into a **game's** exe
  folder. Its own requirements are a DX12 game that natively supports DLSS
  upscaling and frame generation (and native MFG support for multi-frame).
  It contains no capture, decode, or standalone generation API, and cannot
  act on a captured window, browser, or video file.
- RTX 20 claims rest on the bundled `dlssg_sm86` unlocker (kernels extracted
  and recompiled for SM86/SM75) and an unmodified `nvngx_dlssg.dll`, with no
  2070 Super-specific evidence found in the files read.
- Supply chain is the blocker as well as scope: `build-optiscaler.ps1`
  downloads a patched `nvngx_dlssnr.dll` from a personal Dropbox link and
  another DLL from `files.catbox.moe` with no hash or signature check (only
  the SM86 SR/RR payloads are hash-checked). The repo itself warns against
  multiplayer/anti-cheat titles. Its MIT file covers only the wrapper; the
  NVIDIA binaries remain proprietary and non-redistributable. Verdict:
  exclude it. The legitimate research direction it points to (own
  Streamline/NGX host with estimated motion) still fails on RTX 20 per
  NeuralScreen's table and NVIDIA's support matrix, so it is not the next
  step either. FRUC remains the documented Turing-capable NVIDIA path.

### Round 2 clarifications: C-API usability, host language, DLSS-NR on Turing

- **open-svpflow C API: usable without rewriting the algorithm.** The
  author's `interpolini` proves the pattern end-to-end (offline files):
  `libloading` loads `open_svpflow.dll`, calls `osvp_create(plugin_dir)`
  with the same folder holding `svpflow1_vs.dll` + `svpflow2_vs.dll`,
  feeds frames through an indexed `read` callback, sets `gpu:1` and
  `gpuid:[...]` from `osvp_gpu_info`, and pulls with `osvp_get_frame_step`.
  At EOF/underrun it repeats the last frame instead of erroring, which is
  exactly the live-capture policy we need. What we must write ourselves is
  only the host glue: FFI declarations plus a thread-safe ring-buffer
  reader (interpolini's GPL-3.0 wrapper is ~900 lines; ours can be a
  smaller C++ subset reimplemented independently). interpolini itself is
  file-only (ffmpeg decode, no capture), so streaming remains to be proven
  by our probe. A CI template to build the three DLLs from the pinned
  revision is at `windows/open-svpflow.workflow.yml`.
- **Host language: stay C++ for the MVP.** The existing C++/WinRT/D3D11
  host already builds in about a minute on GitHub Actions and runs on the
  laptop; FFI to the C API from C++ is trivial. A Rust host would mean
  rewriting capture/presentation on `windows-rs` for no proven gain.
  Revisit Rust only if the direct-core route (linking `svpflow-core`
  instead of the C API) becomes necessary, since that route is Rust-native.
  "NeuralScreen as MVP" therefore means its loop shape — capture, bounded
  backend queue, separate presenter — not its languages or process split.
- **DLSS-NR on a 2070 Super: the honest blocker.** DLSS Unlocked does not
  hand us a model to run; it intercepts games that already call DLSS and
  swaps in patched runtimes. To run NR on captured video we would have to
  be our own NGX host (as NeuralScreen's worker is) **and** have an
  `nvngx_dlssnr.dll` that creates the feature on Turing. The signed
  310.9.16 runtime refuses below Blackwell. The only demonstrated way past
  that is a leaked universal 310.8 build plus an in-memory nvapi
  architecture hook (NeuralScreen; confirmed on RTX 40, unverified on
  RTX 20, and flagged by its author as likely licence-conflicting), or
  DLSS Unlocked's patched DLL from an unpinned Dropbox link. Neither may
  be shipped by this project, and we will not download either. The
  legitimate probe is narrower: build a minimal NGX host against the
  official SDK and test feature creation on the 2070 Super with a
  legitimately obtained runtime. Expected result is refusal, which would
  close DLSS-NR on this card cleanly; DLSS-G on Turing has the same gate,
  leaving FRUC as the supported NVIDIA frame-generation path. DLSS 4.5
  (transformer super-resolution / dynamic multi-frame) should not be
  conflated with DLSS-NR: SR is officially supported on RTX 20, frame
  generation is not.
