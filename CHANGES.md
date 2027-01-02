# Changes

## 01/01/2027

- Audited the sandbox and supplied reference material without executing the
  reference binaries. Recorded hashes, bitness, imports, exports, versions,
  and provenance limitations.
- Inspected NeuralScreen's capture, rendering, and generation paths, and
  identified NVIDIA FRUC and open-svpflow's C API as candidates for later
  controlled tests.
- Added a portable latest-frame buffer, static PE inspection tool, and
  standard-library unit tests.
- Prepared an untested, read-only Windows environment report and documented
  the first capture experiment and benchmark protocol.
- Compared the later 64-bit attachments with the archive byte for byte and
  checked their release context against SVP's changelog.
- Added a WGC/D3D11 pass-through preview with optional timing
  traces, an independently testable trace analyser, and Windows build notes.
- Prepared a manually triggered GitHub Actions build and download instructions.
- Uploaded project sources to the public repository. GitHub rejected the
  workflow path for the connected credential; the owner installed the
  prepared workflow.
- The first GitHub-hosted Windows build passed its tests, compiled the preview,
  and uploaded an artifact without testing graphics capture on the runner.
- The user reported that the preview worked on the target laptop, but the
  terminal window list was difficult to use. Prepared a native, scrollable
  picker with search and refresh; it still needs a Windows build and test.
- Expanded the trace analyser to report pacing, 99th-percentile timings,
  compositor-to-receipt time, and acquisition gaps. Tested with synthetic
  traces; real capture timing remains unmeasured.
- Added an experimental D3D11 block-motion 2x path and a small synthetic CPU
  reference. The [Windows build](https://github.com/kingwatam/frameception/actions/runs/53104826483)
  succeeded; its GPU shader, visual quality, pacing, and audio delay have not
  yet been tested.
- Added a Windows-only test that compiles the embedded shaders without a
  capture session. It has not yet been run on Windows.
- Analysed a user-provided 2x log: intermediate presents were attempted on
  integrated graphics. Added an adapter selector that prefers NVIDIA when available;
  this selector has not yet been built or tested.
- Removed an unshipped, defective on-video text overlay after review found
  resource-management bugs. Replaced it with live title statistics: output
  present attempts per second, late skips (2x), and the dropped total, in
  both modes. This revision has not yet been built.
- Made the Windows default adapter the picker default after a user report of
  the preview not appearing, and added an automatic fallback to it when a
  chosen adapter fails, with a console line for each setup stage.
- Suppressed capture-to-receipt percentiles when any timestamp differences are
  negative, as observed in the user's console log.

## 02/01/2027

- Re-audited NeuralScreen, open-svpflow, and DLSS Unlocked at current heads,
  including licences and supply chains. Corrected the earlier note that the
  adapter selector "prefers NVIDIA": it now defaults to the Windows default
  with automatic fallback.
- Direction revised: keep the single-process D3D11 design; NeuralScreen is a
  concepts-only reference (PolyForm Strict, no code reuse); DLSS Unlocked is
  excluded (game-only proxy-DLL pack, patched NVIDIA binaries from unpinned
  file hosts); the experimental block-matching 2x path is frozen pending a
  comparison point.
- Next step is a bounded open-svpflow C-API feasibility probe using
  source-built, hash-pinned plugin DLLs (Apache-2.0), not an architecture
  overhaul. Details in `RESEARCH.md`, `ARCHITECTURE.md`, `SECURITY.md`, and
  `NEXT.md`.
- Round 2 clarifications: the C API is usable without rewriting the
  algorithm (interpolini proves the loading/callback pattern; GPL, so
  reimplement the glue independently); the host stays C++ for the MVP;
  DLSS-NR on Turing is blocked legitimately (signed runtime refuses below
  Blackwell; leaked/patched runtimes excluded). Added a GitHub Actions
  template to build the pinned open-svpflow DLLs.
- Implemented a first open-svpflow feasibility probe as
  `frameception_preview.exe --svp-probe`: synthetic 640x360 frames at
  30 fps through a ring-buffer read callback, 2x pull, latency/distinct
  metrics. Reviewed by a free worker sub-agent (one queue-wait logic bug
  and missing includes found and fixed); a ChatGPT consult timed out
  repeatedly and is outstanding. Needs a Windows build and a laptop run
  with source-built plugin DLLs.
