# Next actions

1. Confirm the live title statistics and Windows-default adapter on the
   laptop (adapter-fix build). Record the adapter actually used; test NVIDIA
   selection only as an explicit opt-in.
2. Build open-svpflow from a pinned source revision in GitHub Actions
   (nightly-2026-12-16 toolchain, edition 2024): `svpflow1`, `svpflow2`,
   `svpflow-capi`. A ready template is at `windows/open-svpflow.workflow.yml`:
   copy it to `.github/workflows/open-svpflow.yml`, commit, and run it
   manually. Record commit and DLL hashes. Do not use release binaries
   or the supplied SVP DLLs. See `SECURITY.md`.
3. Run one bounded feasibility probe on the laptop before any overhaul:
   synthetic moving content pushed at a fixed 30 fps into a constant-rate
   ring buffer; a dedicated pull thread calls `osvp_get_frame_step` for 2x
   output; underrun duplicates the last frame. A first version exists as
   `frameception_preview.exe --svp-probe [plugin-dir]` (640x360, CPU): it
   still needs a Windows build and a laptop run with the step-2 DLLs.
   Measure first-output latency, callback indices and repeats, requested
   lookahead, queue depth, conversion cost, memory growth, and sustained
   output cadence, including one capture interruption and restart. Success
   means roughly 60 distinct outputs per second from a 30 fps input, bounded
   memory/latency, no deadlock, and visibly smoother motion. Failure means
   reassess chunked clips or direct core use; do not pile on workarounds.
4. Only if the probe passes: wire the same bridge to WGC capture
   (BGRA to YUV420P8 conversion cost included), then add a presenter thread
   with a bounded queue and a target-aligned overlay. Keep the separate
   preview as the diagnostic view. Measure audio delay separately; never
   claim sync from present attempts.
5. Evaluate NVIDIA FRUC with the official SDK as the second backend, then
   compare backends on copies, conversion, latency, repeated-frame
   behaviour, licensing, and visual results. DLSS Unlocked is excluded
   (see `RESEARCH.md`); do not load the supplied reference DLLs.
6. Develop cadence recovery and scene-cut handling from captured test traces.
   Keep capture timestamps separate from player timestamps and handle
   uncertainty; validate against a source with known frame identities.
7. Select a small licensed clip set and implement a lightweight comparison
   runner. Test RIFE 4.18, newer RIFE variants, and Nano under comparable
   conditions when a suitable GPU environment exists.
8. Continue bounded research into frame generation, feature reuse, optical
   flow, video super-resolution, and direct player integration as needed.
   Do not adopt a model based solely on the reported timings in `RESEARCH.md`.

Blockers: the current sandbox has no Windows desktop, compiler, GPU, CUDA, or
graphics session, and no Rust toolchain for the open-svpflow build. A user
log shows 2x present attempts on integrated graphics; the adapter fix, the
open-svpflow C-API live path, actual display behaviour, and target-device
performance remain unverified. NeuralScreen code and DLSS Unlocked binaries
are excluded on licence/security grounds (see `SECURITY.md`).
