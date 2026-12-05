# todo: uncommitted GPU and sleep work (iOS 15, 2026-12-05 evening)

Everything changed since commit 742528a apart from the handover, which is committed and pushed
(`docs/HANDOVER-IOS15.md`, section 8 step 1 and the results table, rows 20:20 to 21:52).
The same changes are still in the working tree. This folder is a copy, so the state can be kept or
reapplied if the working tree is reset.

* `changes.patch`: `git diff` of the four source files against 742528a. Apply with `git apply todo/changes.patch`.
* `files/`: the four changed files, at their repository paths.
* `kernel-backup/`: the copies taken before each edit (also under `kernel-backup/` in the tree).

| File | Change | Tested |
|---|---|---|
| `userland/OP2Metal/OP2Metal.m` | answers `newPipelineLibraryWithFilePath:error:` with nil; this fixed the crash in Apple's `MTLPipelineDescriptions` | yes, 20:20 |
| | traces inherited Apple Metal methods (each logged once, then run; `OP2MTL_NOTRACE=1` turns it off) | yes, 21:30 (diagnostic) |
| | watchdog stack samples every 40 s from 90 s on, 5 times | yes, 21:36 (diagnostic) |
| `userland/op2mtl/op2mtl.c` | skips unused vertex attributes (`driver_location == ~0u`); maps formats 43 (BGR5A1) and 550–555 (XR to 8-bit BGRA) | yes, 20:56: all 43 pipelines build |
| `xnu/.../IOPMrootDomain.cpp` | system sleep refused on MSM8994 (`syssleep=1` turns it back on); this fixed the panic in `IOCPU.cpp:270` at about 295 s | yes, 21:19 |
| `xnu/.../arm/OP2Framebuffer.cpp` | the empty-frame check cleans and invalidates the cache lines it samples when `metal>=2`. Before, it read stale zeros, so GPU frames were never shown and the boot splash stayed | boot of 21:52, result pending |

The phone's userdata already holds the matching builds, written in place into their slots:
OP2Metal (2 MiB slot) and `op2mtl.dylib` (24 MiB slot).

The two diagnostics (the trace and the periodic samples) can be left out of the final commit, or made opt-in.
