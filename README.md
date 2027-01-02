# Frameception

Frameception is a research project for model-independent video interpolation.
The first goal is a selected-window, pass-through capture experiment on Windows,
followed by frame doubling if the capture path works. The longer-term goal is
better motion reconstruction than conventional SVP at comparable smoothness,
within the limits of an RTX 2070 Super laptop GPU.

## Current status

As at 02/01/2027, the user reports that an initial pass-through preview works
on the target Windows laptop. An experimental 2x motion-interpolation path
has since compiled on a GitHub-hosted Windows runner. An initial laptop log
shows intermediate present attempts on integrated graphics; displayed frame
rate and visual quality remain unverified. The direction has been revised
after re-auditing NeuralScreen, open-svpflow, and DLSS Unlocked: keep the
single-process D3D11 design, treat NeuralScreen as concepts only, exclude
DLSS Unlocked, and make the next step a bounded open-svpflow C-API
feasibility probe (see `RESEARCH.md`, `ARCHITECTURE.md`, and `NEXT.md`).
The development sandbox is Debian Linux, with Python 3.13 and network
access, but no exposed GPU, CUDA, Windows APIs, or display server. No
compiler was found on PATH, and no Windows mount was found at `/mnt/c`.

The project currently contains:

- A Windows selected-window WGC/D3D11 pass-through preview prototype. An
  earlier build was reported working on the target laptop. A newer window
  picker has been prepared and needs testing.
- An experimental GPU block-motion interpolator intended to insert one
  intermediate frame between sampled capture frames. An initial run used
  integrated graphics; NVIDIA adapter selection remains opt-in and untested.
- Live present-attempt and drop statistics in the preview window title, in
  pass-through and 2x modes.
- A portable reference buffer with bounded capacity, optional age expiry,
  generation resets, and drop counters. It holds payload references unchanged.
- A static Portable Executable (PE) inspector for the supplied reference DLLs.
- A capture-trace analyser for pacing and compositor-to-receipt timing. It
  has only been tested with synthetic traces.
- A read-only Windows environment report script, not yet tested on Windows.
- Research, security, benchmark, and next-step notes linked below.

There is **no verified real-time frame doubling, player integration, or
measured GPU performance yet**. The initial capture report is not a benchmark.
The Python buffer is a reference for testing policy, not a claim about native
GPU resource ownership.

## Windows build on GitHub

The manually triggered Windows preview workflow builds an x64 preview and
uploads it as an Actions artifact. The
[2x prototype build](https://github.com/kingwatam/frameception/actions/runs/53104826483)
succeeded on 01/01/2027. It did not test the shader, capture, or presentation
on a real desktop or GPU.

GitHub Actions looks for the workflow at
`.github/workflows/windows-preview.yml`. If it is not present in the
repository, a repository owner can copy the
[workflow template](windows/windows-preview.workflow.yml) there and commit it.

After the workflow is on the repository's default branch, open **Actions**,
select **Build Windows preview**, and choose **Run workflow**. Open the
completed run and download **frameception-windows-preview** from its
Artifacts section. Artifacts require repository access and expire after up
to 14 days; this is not a GitHub release. The workflow packages the preview,
a launcher, instructions, and the Microsoft licence notice. A user reported
that the first download displayed a preview on the target laptop.

The workflow only runs when requested. GitHub-hosted Windows jobs and
artifact storage for a private repository count towards the repository
owner's [Actions allowance](https://docs.github.com/en/billing/concepts/product-billing/github-actions)
and can incur charges beyond it.

## Test

The portable tests use only the Python standard library:

```sh
python3 -m unittest discover -s tests -v
```

`tools/inspect_pe.py` reads PE metadata and strings without executing a file:

```sh
python3 tools/inspect_pe.py /path/to/reference.dll
```

For a later Windows check, inspect `scripts/windows_environment.ps1` and run it
in a normal, non-elevated PowerShell session. It prints the Windows version,
display adapters and modes, tool availability on the current PATH, and, where
the PowerShell runtime permits, a Windows Graphics Capture support query. Its
results have not been validated on Windows. From the project directory:

```powershell
powershell -NoProfile -File .\scripts\windows_environment.ps1
```

Review its output before sharing. If local execution policy blocks it, do not
change or bypass the policy; report the limitation instead.

## Notes

- [Windows preview build and test instructions](windows/README.md)
- [Architecture and first Windows experiment](ARCHITECTURE.md)
- [Research and source audit](RESEARCH.md)
- [Reference provenance and security](SECURITY.md)
- [Benchmark protocol](BENCHMARKS.md)
- [Next actions and blockers](NEXT.md)
