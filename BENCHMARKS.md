# Benchmark notes

## Results from this workspace

The user reported that an initial capture preview worked on the target laptop.
No controlled capture benchmark, model inference, image-quality benchmark, or
GPU performance experiment has been run. Portable unit tests check buffer
policy and static PE parsing; their runtime is not a performance result.
Synthetic greyscale tests also check the direction of a CPU reference block
matcher and that it does not modify its inputs. They do not test the GPU
shader, real video, scene cuts, or runtime performance.

An initial target-machine run submitted intermediate frames using an
integrated graphics adapter. This was not a controlled benchmark and did not
establish picture quality or actual display scan-out. Some observed compositor
timestamps were later than their recorded receipt QPC; the cause is unknown.
Do not interpret timestamp subtraction as measured latency until this
discrepancy is understood.

## Planned backend feasibility probe (not a benchmark harness)

Before comparing backends, run one bounded probe of the open-svpflow C API
on the laptop (see `NEXT.md`): fixed-rate synthetic motion at 30 fps in,
2x pull out. Record first-output latency, callback indices/repeats,
lookahead requests, queue depth, BGRA-to-YUV conversion time, memory growth,
and distinct outputs per second (generated vs duplicated), plus behaviour
across an interruption/restart. Provisional pass: about 60 distinct outputs
per second, bounded memory and latency, no deadlock, and visibly smoother
motion than the source. Present attempts alone never count as success.

## Capture trace

For a short optional trace, use the `--trace` instructions in
[`windows/README.md`](windows/README.md). The download's `README.txt` also
explains how to save a trace without installing Python. A trace can be analysed
locally using `tools/capture_trace.py`.

The analyser reports median, 95th percentile, and 99th percentile timings for
compositor-to-receipt, present calls, and receipt-to-present-return. The
compositor timestamp is documented as QPC-based, and receipt is measured after
the frame-pool drain. Negative differences are reported, and all
compositor-to-receipt percentiles are suppressed when any occur. Intervals
between capture timestamps refer only to traced present attempts; repeated
timestamps are retained and regressions excluded from their median.

Present attempts per second includes attempts with a nonzero status and is not
the rate displayed on the monitor. Sequence gaps count acquired frames omitted
between traced attempts and overlap with the superseded count. Neither reveals
frames lost before acquisition. No trace field identifies decoded media frames
or includes display scan-out, so these results do not establish source cadence
or end-to-end latency.

## Minimal protocol

Start with a handful of licensed, versioned frame triplets and short clips.
Record source URL, licence, native frame rate, resolution, colour format,
frame indices, hashes, crop, and whether the clip is synthetic or captured.
For native high-frame-rate ground truth, retain the outer source frames and
compare the generated midpoint to an actual captured midpoint at the correct
timestamp. Do not treat a 24 fps film as ground truth for its unseen frames.

Frame-rate arithmetic matters: 120 fps footage supports exact 30→60 midpoint
tests using every fourth input frame and the frame two positions between them.
It does not contain an exact temporal midpoint between adjacent 24 fps samples
at the same speed: those samples are five 120 fps frames apart. Use suitable
48/96/144/240 fps footage for exact 24→48 timing, or explicitly report any
retiming or approximation. Verify the actual fractional rates.

Compare generated frames at equivalent effective smoothness, with the same
frames, resolution, precision, hardware, and output timing. Report generated,
repeated, skipped, and scene-cut frames separately. A backend that repeats
frames to suppress artefacts must not receive the same smoothness credit as
one that produces a true intermediate. Measure visual quality at faces, hair,
hands, edges, fine texture, film grain, fast motion, disocclusions, pans, and
cuts. Use blinded visual review alongside PSNR, SSIM, LPIPS, edge/texture
measurements, and temporal consistency. Do not infer perceptual superiority
from one metric.

Measure backend-only generated frames/s and end-to-end capture-to-present
throughput separately. Include median and p95/p99 timing, dropped and repeated
frames, present timing, RAM, VRAM, CPU/GPU utilisation, power, and thermal
behaviour where available. Record warm-up, models, weights, checksums, device,
driver, precision, concurrency, and included copies or conversions. Test
sustained playback with normal decoding load. A 24→48 pipeline averages one
generated frame per 41.7 ms, and 24→72 averages one per 20.8 ms, but the
individual presentation deadlines can be tighter and future-frame lookahead,
capture, rendering, and audio delay remain additional constraints.

## Candidate material

- [UVG](https://ultravideo.fi/dataset.html) lists 50/120 fps footage under
  CC BY-NC 3.0. The 120 fps `Beauty` source includes a face and hair and offers
  a 1080p version. It is useful for 30→60 evaluation; check attribution and
  non-commercial restrictions. No files have been downloaded.
- [Xiph test media](https://media.xiph.org/video/derf/) provides individual
  sequences under varying terms. The index labels several 720p60 clips public
  domain, but says some source frame rates are inferred and may be wrong.
  Verify each clip and its licence before use.
- [Sintel](https://durian.blender.org/sharing/) and
  [Tears of Steel](https://mango.blender.org/about/) are CC BY 3.0 films with
  attribution conditions. They are useful for viewing cinematic motion, not
  as native high-frame-rate midpoint ground truth. Verify the particular
  release and its actual frame rate before use.
- Vimeo90K and SNU-FILM are established research candidates; source terms,
  exact splits, and redistribution rights still need verification.

## Published Practical-RIFE sample

The [pinned upstream table and protocol](https://github.com/hzwer/Practical-RIFE/blob/0ad9b77d61b63121219e605f0c00649ad05aeab0/docs/model-performance.md)
support the previously quoted 4.18 mean LPIPS of 0.019009 versus 4.26's
0.020685 on that particular sample. This is an upstream report, not our
replication. It uses 64 cases in each of three domains, 448×256 or 960×540,
CPU FP32, four threads, midpoint inference, and an equal-domain mean.
Community-mirror split equivalence is unverified. FFmpeg timing includes
process startup and colour conversion whereas neural timing is model-forward
only, so the timing comparison is not like-for-like.

The cited `tools/benchmark_426.sh` exists at that revision. Its script was
inspected, not run: it creates a virtual environment, installs packages,
downloads weights and inputs, and requires Python 3.10 or 3.11 by default.
This sandbox has Python 3.13 and no model dependencies. The reason for the
sampled 4.18 quality ranking is not established.
