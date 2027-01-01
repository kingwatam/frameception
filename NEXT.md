# Next actions

1. Test the WGC/D3D11 pass-through prototype from the successful
   [GitHub build](https://github.com/kingwatam/frameception/actions/runs/53099992353)
   on the target Windows laptop.
   Test actual capture, resize, interruption, no feedback, timestamps, and
   sustained presentation. Follow `windows/README.md` and fix any build or
   runtime failures before adding a backend.
   Obtain a Windows-side environment report and available display refresh
   modes when needed. The read-only `scripts/windows_environment.ps1` is
   prepared but untested. Do not bypass execution policy or request elevation.
2. After pass-through works, evaluate NVIDIA FRUC with the official SDK and
   separately evaluate open-svpflow's C API. Compare copies, conversion,
   latency, repeated-frame behaviour, licensing, and visual results. Do not
   load the supplied reference DLLs.
3. Develop cadence recovery and scene-cut handling from captured test traces.
   Keep capture timestamps separate from player timestamps and handle
   uncertainty; validate against a source with known frame identities.
4. Select a small licensed clip set and implement a lightweight comparison
   runner. Test RIFE 4.18, newer RIFE variants, and Nano under comparable
   conditions when a suitable GPU environment exists.
5. Continue bounded research into frame generation, feature reuse, optical
   flow, video super-resolution, and direct player integration as needed.
   Do not adopt a model based solely on the reported timings in `RESEARCH.md`.

Blockers: the current sandbox has no Windows desktop, compiler, GPU, CUDA, or
graphics session. The Windows preview compiled in GitHub Actions but has not
been tested on the target laptop. No Windows capture, interpolation, licence
compatibility, or target-device performance has been verified.
