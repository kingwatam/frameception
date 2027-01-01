# Next actions

1. Test the revised picker and 2x motion prototype on the target laptop. The
   [2x build](https://github.com/kingwatam/frameception/actions/runs/53104826483)
   compiled but did not test the shader or graphics output. Check scrolling,
   search, refresh, untitled windows, minimised windows, and cancellation. An earlier
   [GitHub build](https://github.com/kingwatam/frameception/actions/runs/53099992353)
   displayed a preview according to the user.
    Test pass-through and 2x capture, resize, interruption, no feedback, and
    sustained presentation. Check original and intermediate attempt counters,
    visual artefacts, and audio delay. Follow `windows/README.md` and fix build
    or runtime failures. A trace analyser is prepared for the pass-through
    pacing baseline but has only been tested with synthetic data.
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
graphics session. The initial Windows preview compiled in GitHub Actions and
was reported working on the target laptop. The revised picker and 2x backend
have compiled but have not been tested on the laptop; shader behaviour, licence
compatibility for other backends, and target-device performance remain unverified.
