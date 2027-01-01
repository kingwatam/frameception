# Next actions

1. Add the prepared workflow to `.github/workflows/windows-preview.yml` on
   GitHub. The repository is public, but the connected credential was
   rejected when writing that path. The identical template is at
   `windows/windows-preview.workflow.yml`.
2. Run the manual Windows preview workflow. It has not yet run and does not
   test capture on a desktop.
3. Test the WGC/D3D11 pass-through prototype from the build on Windows.
   Test actual capture, resize, interruption, no feedback, timestamps, and
   sustained presentation. Follow `windows/README.md` and fix any build or
   runtime failures before adding a backend.
   Obtain a Windows-side environment report and available display refresh
   modes when needed. The read-only `scripts/windows_environment.ps1` is
   prepared but untested. Do not bypass execution policy or request elevation.
4. After pass-through works, evaluate NVIDIA FRUC with the official SDK and
   separately evaluate open-svpflow's C API. Compare copies, conversion,
   latency, repeated-frame behaviour, licensing, and visual results. Do not
   load the supplied reference DLLs.
5. Develop cadence recovery and scene-cut handling from captured test traces.
   Keep capture timestamps separate from player timestamps and handle
   uncertainty; validate against a source with known frame identities.
6. Select a small licensed clip set and implement a lightweight comparison
   runner. Test RIFE 4.18, newer RIFE variants, and Nano under comparable
   conditions when a suitable GPU environment exists.
7. Continue bounded research into frame generation, feature reuse, optical
   flow, video super-resolution, and direct player integration as needed.
   Do not adopt a model based solely on the reported timings in `RESEARCH.md`.

Blockers: the current sandbox has no Windows desktop, compiler, GPU, CUDA, or
graphics session. The Windows preview source has not been compiled or run.
Portable queue, trace-parser, and PE-parser tests are available; no Windows
capture, interpolation, licence compatibility, or target-device performance
has been verified. The hosted build has not yet run.
