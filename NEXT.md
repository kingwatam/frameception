# Next actions

1. Build and test the graphics-adapter selector. The picker defaults to the
   Windows default adapter, the only selection shown to work on this laptop;
   confirm the actual adapter in the console. Test NVIDIA selection opt-in.
2. Verify that intermediate images visibly differ from originals, then test
   resizing, interruption, feedback, and sustained presentation. Measure
   actual display pacing, image quality, and audio delay. Investigate logged
   cases where the capture timestamp appears later than receipt before
   interpreting timestamp differences as latency.
3. Obtain a Windows-side environment report and available display refresh
   modes when needed. The read-only `scripts/windows_environment.ps1` is
   prepared but untested. Do not bypass execution policy or request elevation.
4. Evaluate NVIDIA FRUC with the official SDK and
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
graphics session. A user log shows 2x present attempts on integrated graphics; the
new adapter selector, actual display behaviour, other backend licences, and
target-device performance remain unverified.
