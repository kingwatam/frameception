# Security and provenance

The supplied `components.xml` identifies a cracked SVP distribution.
All supplied binaries and the archive are **untrusted reference material**.
They were read statically; none was loaded, executed, installed, modified, or
redistributed. No licensing or runtime checks were bypassed.

The archive contains executable DLLs, a nested 7z archive, batch files, and a
registry file. The installation batch requests elevation, copies DLLs into
Windows system directories, and imports registry changes. Do not run it or
copy its DLLs into system directories. The nested 7z contents were not audited.

## Supplied attachment fingerprints

SHA-256 identifies the bytes inspected; it does not establish origin or safety.
Version fields and PE timestamps are unauthenticated metadata. The three
standalone DLLs contain no embedded PE certificate table. This does **not**
exclude a catalog signature and is not a signature verification.

| File | Bytes | SHA-256 | Static finding |
| --- | ---: | --- | --- |
| `AviSynth.dll` | 1,512,960 | `a3ebefd85bb3aad0cbeb4c805f7ee321b7f3bbbdeb4408c326d1a4742cbaa0cf` | x86/32-bit; version field 0.1.0.0; string identifies AviSynth+ r2455 |
| `svpflow1.dll` | 563,200 | `5ff90fcbfa73c96fe7646d7210367bddc50eef67bbbf839fbec549684da3be05` | x86/32-bit; version field 4.0.0.132 |
| `svpflow2.dll` | 670,720 | `4c93d2c9a5debbddeb429e9e52d86cd0e9bbf3b9b68626274ed2ec289e91830b` | x86/32-bit; version field 4.0.0.136 |
| `supersvp-master.zip` | 7,153,547 | `36f025580998d4fc1aa151b3dda102e1d1d0746869dcea1e8f45fcb4db122197` | 34 ZIP members, including additional binaries |

Both standalone SVPflow DLLs export `_AvisynthPluginInit3@8` and
`svpGetVersion`, not a documented raw-frame processing API. Their normal
import tables list `KERNEL32.dll` for flow1 and `KERNEL32.dll`, `SHELL32.dll`,
and `WINMM.dll` for flow2. Absence of an import does not rule out dynamic
loading. Flow2 contains OpenCL kernel API names and `flowgpu.cl` strings;
these are evidence of references, not proof that any GPU path works.

The ZIP also contains **different** 32-bit and 64-bit SVPflow builds. The
64-bit files have version fields 4.3.0.156 and 4.3.0.160, with SHA-256:

- flow1: `99f2aaf2e95d3c3b7d56097fdd845ed7bf6920e034eb9951ead745146fa908e3`
- flow2: `ecab698822f0934ef02760197dd340d9b5146f4e6db831e3d51cb55959ec9fe4`

These 64-bit files are equally untrusted and are not a runtime solution.
The separately supplied 64-bit `svpflow1.dll` and `svpflow2.dll`, received
after the initial audit, are **byte-for-byte identical** to those two ZIP
members. Their untrusted COFF timestamps are 13/12/2018 and 28/03/2019
respectively. They export `AvisynthPluginInit3` and `svpGetVersion`; the
flow2 strings include `SVSmoothFps_NVOF` and `NvOFAPICreateInstanceCuda`.
Neither has an embedded certificate table. Separate delivery and matching
hashes do not establish provenance or permission to use the binaries.

The [vendor changelog](https://www.svp-team.com/news/) dates SVPflow 4.3.0.160
to 29/03/2019. Version 4.3.0.161 fixed two NVIDIA optical-flow issues;
4.3.0.165 later added the Windows/macOS Manager requirement, and 4.3.0.168
was released on 28/07/2019. This does not establish the behaviour or licence
of these particular older files. Do not infer that the 4.3.0.168 Manager
requirement applies unchanged to them.

Text files `base.avs`, `base.py`, `generate.js`, `override.js`, and
`components.xml` were supplied as text in the conversation, not as separate
files available for hashing.

`tools/inspect_pe.py` parses headers, named exports, normal imports, a
certificate-directory entry, a candidate fixed-version signature, and a
sample of ASCII strings. It does not validate Authenticode, catalog signatures,
the complete resource tree, delay imports, or malware. Its output is not a
security clearance. Prefer established PE tools and Windows signature
verification for a later independent check.

## Future dependencies

- Obtain runtimes only from their authorised maintainers, inspect build and
  installation steps, verify hashes/signatures against a trustworthy source,
  and review the specific version's licence before use or distribution.
- SVPflow1 is GPL; the official documentation describes SVPflow2 as
  closed-source. The vendor's Windows release requires SVP Manager to run.
  See [SVPflow documentation](https://www.svp-team.com/wiki/Manual:SVPflow)
  and [downloads](https://www.svp-team.com/get/).
- The [NVIDIA Optical Flow SDK licence](https://docs.nvidia.com/video-technologies/optical-flow-sdk/license/index.html)
  imposes conditions and restrictions on its SDK and distribution. It is not
  an open-source licence. Review the terms for the version actually obtained;
  no SDK has been downloaded or accepted in this workspace.
- NeuralScreen's licence restricts copying, modification, derived works, and
  distribution. Its own notices identify one bundled neural-rendering DLL as
  a leaked non-public build. Do not copy its code or use its bundled runtimes.
- Prefer inspectable source and SafeTensors or ONNX where appropriate. A
  checkpoint or model format does not make a runtime or dependency trustworthy.
  The inspected Open-Frame-gen `NanoEngine` uses `torch.load` without an
  explicit `weights_only` argument; do not load untrusted checkpoints.

## Revised-direction dependencies (02/01/2027)

- **open-svpflow (Apache-2.0):** build the three DLLs (`open_svpflow`,
  `svpflow1_vs`, `svpflow2_vs`) from a pinned commit in our own CI and
  hash-pin the artifacts. Its C-API host loads plugin DLLs from a
  caller-supplied `plugin_dir` with no signature check and never unloads
  them, so load only from our own install directory. The toolchain is
  pinned to `nightly-2026-12-16` with edition 2024 / Rust 1.89; treat that
  as a supply-chain input to record, not a casual download. Its companion
  `interpolini` and `smoothie-rs` are GPL-3.0: use them as references for
  the integration pattern only, do not copy their code into this project
  unless its licence direction changes deliberately.
- **NeuralScreen (PolyForm Strict):** no code, shaders, protocol, or bundled
  NVIDIA DLLs may be copied, modified, or built upon without the author's
  permission. Ideas and public-API behaviour only. Its bundled NGX runtimes
  include a build its own notices call leaked/non-public; do not use them.
- **DLSS Unlocked: do not use.** It installs proxy DLLs into a game's
  folder and fetches patched NVIDIA binaries from personal Dropbox/Catbox
  links without hash or signature verification. The wrapper's MIT licence
  does not cover those proprietary binaries, and the project warns of
  anti-cheat account bans. It also has no path to captured video (see
  `RESEARCH.md`). Do not download its binaries or add its installer to any
  build, including "just to test".
- Building our own NGX/Streamline host does not change this: it still needs
  a DLSS-NR runtime that creates its feature on Turing, and the only known
  ones are a leaked universal build used with an in-memory architecture
  hook or DLSS Unlocked's patched DLL. Neither may be downloaded,
  redistributed, or shipped by this project. A legitimate NGX probe may
  use only a runtime obtained through NVIDIA's official SDK channels, on
  the user's own machine, with no architecture spoofing.
