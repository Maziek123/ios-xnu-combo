# iOS 15 kernel bring-up: where the `ios15` branch stands (2026-12-01, evening)

Written after the first day on the Mac with the cloud handover (HANDOVER-2026-12-01-ios15.md, not in the repo).
Plan and milestone numbers: docs/IOS15-MILESTONES.md. Per-driver carry-over list: docs/IOS15-DRIVERS.md.

## 1. In one paragraph

The iOS 15 kernel (Apple's xnu-8020.140.41, which reports itself as Darwin 21.6.0 = iOS 15.6) now **builds on
this Mac and boots on the phone**. It runs through the whole kernel bootstrap, the I/O Kit start, our platform expert
and CPU 0, with timer interrupts arriving, then goes quiet until the deadline resets the phone into TWRP. That is
milestone **I2 (pass)** and most of **I3**. Nothing is committed: all of it is uncommitted work on `ios15`.

## 2. Milestones

| | Exit criterion (IOS15-MILESTONES.md) | Status |
|---|---|---|
| I0 | toolchain builds 8020 to the first real error | **done** (Xcode 13.4.1, section 4) |
| I1 | MSM8994 config links a kernel | **done**: `mach.development.msm8994`, 14.6 MB arm64, platform iOS, minos 15.0 |
| I2 | kernel lines in the kept log after `fastboot boot`; deadline restart lands in TWRP | **pass** (boot 7, 20:10) |
| I3 | scheduler ticks, kernel threads run | **partly**: timer IRQ 20 reaches `sleh_irq` (4 ticks logged), OP2CPU's own thread runs; what the kernel does in the quiet 120 s is unknown |
| I4-I12 | USB console ... sapd | not started (I5's `OP2PlatformExpert` already ported in a minimal form, see 5.3) |

## 3. How to build and boot (as it works now)

```
cd ~/ios-xnu-combo                      # branch ios15
bash tools/build-ios15-i2.sh            # kernel + out/xnu-boot.img (XNU_MAKE_ARGS=-k collects all errors)
bash tools/build-ios15-i2.sh --no-xnu   # repackage only (EXTRA="kt=6" adds boot-args)
SERIAL=<serial> bash tools/boot-daily.sh   # phone in TWRP: BCB cookie + fastboot boot, never flashes
SERIAL=<serial> bash tools/pull-log.sh     # back in TWRP: logs/daily-*.log (ramoops console)
```
- Kernel: `xnu/xnu-8020.140.41/BUILD/obj/DEVELOPMENT_ARM64_MSM8994/mach.development.msm8994` (+ `.unstripped` for
  `xcrun atos -o ... -arch arm64 -l 0xfffffff007004000 <addr>`; the kernel runs unslid).
- Boot-args: `-v debug=0x8 serial=3 -enable_kprintf_spam startup_debug=1 cpus=1 keepsyms=1 op2_deadline=40`.
  The deadline default is now **40 s** (was 120). The image currently in `out/` was built before that change and
  still has 120: the next build picks up 40.
- A full clean build takes a while (serial `-j1`); after a config (`MASTER.*`) change, delete `BUILD/` first.

## 4. Toolchain (what the build uses and why)

| Piece | From | Why |
|---|---|---|
| clang, ld64, nm, strip, **iig, mig** | **Xcode 13.4.1** in `~/xcode-13.4.1/Xcode.app` (tools only; the app does not run on Ventura) | the Xcode generation Apple built 8020 with: Apple clang 13.1.6 has the `__builtin_xnu_type_*` builtins (real kalloc type isolation; patch 04's fallback stays inactive), its `iig` writes the IORPC code 8020 expects |
| SDK files | Xcode 10.3: iPhoneOS 12.4 (kernel), MacOSX 10.14 (host tools) | unchanged; the kernel is built `-nostdinc` |
| platform | `SDKROOT=iphoneos SDKVERSION=15.0` | builds an **iOS** kernel (`XNU_TARGET_OS_IOS`). The macOS SDK made 8020 build its Apple-silicon macOS kernel |
| `availability.pl` | AvailabilityVersions-113 (Apple open source), `~/xnu-build-tools/`, fetched by the script | public SDKs lack it; 8020 needs it for one generated header |

How it is wired: `tools/xcrun` takes tools from `$XNU_TOOLCHAIN` (and iig/mig/migcom from `$XNU_GEN_TOOLCHAIN`)
first when they are set; `tools/build-ios15-i2.sh` sets both to Xcode 13.4.1. Unset (branch `main`), nothing changes.
Tried and dropped: Xcode 26.6 (its `iig` writes `IORPC.kernelContent`, absent in 8020; clang 21 rejects 3 places in
Apple's code). `~/xcode-26.6` is only a link to the Tahoe volume and is no longer used.
`~/Downloads/Xcode_13.4.1.xip` (10.8 GB) can be deleted; the unpacked Xcode is what counts.

## 5. What is on the branch

### 5.1 Committed (`ios15` = `origin/ios15` = 259060f)
`main` as of 96e89a9 + Apple's xnu-8020.140.41 unmodified in `xnu/` (replacing the iOS 12 kernel) +
docs/IOS15-DRIVERS.md. The iOS 12 kernel lives only on `main`.

### 5.2 Uncommitted, from the cloud patches 01-07 (exactly as the patches made them)
`shim/loader.c` (8020 boot_args: 608-byte command line), `tools/env.sh`, `bsd/conf/files`, `bsd/dev/op2_keeplog.c`,
`config/MASTER.arm64.msm8994`, `OP2CPU.h`, `OP2InterruptController.h`, `OP2Watchdog.cpp`, `lib/libcc_kext.a`,
`lib/libfirehose_kernel.a`, `makedefs/MakeInc.{cmd,def,kernel}`, `osfmk/arm/arm_init.c`, `osfmk/arm/proc_reg.h`,
`osfmk/arm64/sleh.c`, `osfmk/kern/debug.c`, `osfmk/kern/kalloc.h`, `osfmk/kern/startup.c`,
`pexpert/arm/pe_identify_machine.c`, `pexpert/arm/pe_serial.c`, `pexpert/pexpert/arm64/{MSM8994.h,Makefile,board_config.h}`.
Also from the patches, then changed by me: `tools/build-ios15-i2.sh`, `OP2CPU.cpp`, `iokit/conf/files.arm64`,
`osfmk/arm64/machine_routines.c`.

### 5.3 Uncommitted, today's fixes (every kernel file backed up first in `kernel-backup/ios15-bringup/pre/`)

**Build: gaps in Apple's open-source 8020 release** (Apple left parts out but kept references to them)

| File | Change | Why |
|---|---|---|
| `EXTERNAL_HEADERS/os/firehose_buffer_private.h` | new, copied from 4903 | missing in 8020; matches the 4903 `libfirehose_kernel.a` patch 05 links |
| `bsd/kern/subr_log.c` | logd is always woken after a merge | that 4903 library returns `void` where 8020 expects "more to read" |
| `bsd/sys/make_symbol_aliasing.sh` | `AVAILABILITY_PL` override | see section 4 |
| `iokit/Kernel/IOBufferMemoryDescriptor.cpp` | `return NULL` -> `return false` in a `bool` function | Apple bug; Apple clang 13 rejects it too |
| `osfmk/arm/pmap.c` | forward declaration, `ptep_get_iommu` for panic text, 2 unused inlines; `pmap_pending_preemption`, `pmap_cs_allow_invalid`, `pmap_cs_fork_prepare` | PPL / code-signing-monitor code not in the release (stubs copy x86's "monitor off" versions) |
| `osfmk/arm64/machine_routines.c` | empty `ml_enable_monitor` (only without PPL) | MSM8994 has no PPL |
| `osfmk/arm64/tunables/tunables.s` | new, empty `APPLY_TUNABLES` | Apple-CPU tunables not public; Cortex-A57/A53 need none |
| `osfmk/arm64/amcc_rorgn.c` | new, empty (`#error` if KTRR/CTRR is ever enabled) | Apple kernel-text lockdown hardware, absent on MSM8994 |
| `osfmk/arm64/kpc.c` | new: Apple's own "no kpc" code copied from `osfmk/arm/kpc_arm.c` + `kpc_pc_capture` | arm64 counter driver not in the release; turning kpc/kperf off breaks Apple's code |
| `config/Private.exports`, `Private.arm64.exports` | 44 entries removed (8 + 36) | Apple-only IOMMU/DART/PPL/image4 symbols this kernel does not contain; checked against its symbol table, wildcard entries kept |

**Boot: found on the phone**

| File | Change | Boot it fixed |
|---|---|---|
| `osfmk/kern/kalloc.c` | cap kalloc_type zones per size class at 20 | boot 1-2: `Assertion failed: n_zones <= 20` (our kernel has far fewer types than Apple's; without the assert it would overrun an array) |
| `tools/mkadt.py --nvram` | empty, valid NVRAM bank in `/chosen` (as iBoot passes) | boot 3: NULL `_format` in `IODTNVRAM::start`. Opt-in: `main`'s device tree is unchanged |
| `iokit/Kernel/IOPlatformExpert.cpp` | skip the UUID hash when no crypto provider is registered | boot 4: NULL `g_crypto_funcs` in `SHA1Init` |
| `osfmk/prng/prng_random.c` | **iOS 12's `op2_prng` ported**: HMAC-SHA256 DRBG from xnu's own corecrypto, registered on first `read_random` | boot 5: NULL `prng_funcs.refresh` |
| `iokit/Kernel/arm/OP2PlatformExpert.cpp` (new), `KernelConfigTables.cpp`, `files.arm64` | **`main`'s platform expert ported** (minimal: no `ml_init_max_cpus`, SHA-256 UUID, no interrupt-controller object yet) + match entries for it and OP2CPU | boot 6: `Unable to find driver for this platform: "N56AP"` |
| `OP2CPU.cpp` | `startCPU` refuses until the AP entry code is ported (`OP2_AP_ENTRY_PORTED`) | link: `op2_secondary_entry` lives in iOS 12's `start.s` (I9) |
| `tools/xcrun`, `tools/build-ios15-i2.sh` | toolchain, iOS platform, `--nvram`, error filter, kernel name `mach.*`, deadline 40 s | build/boot plumbing |

### 5.4 Boot history (all `fastboot boot`, BCB cookie armed, nothing flashed)

| Log `logs/daily-20261201-` | Ended with | Fixed by |
|---|---|---|
| 195741 | kalloc zone assertion | zone cap |
| 195910 (`kt=6`) | same, with the zone table printed | (diagnostic) |
| 200024 | data abort in `IODTNVRAM::start` | NVRAM bank |
| 200221 | data abort in `SHA1Init` | crypto guard |
| 200505 | jump to NULL in `read_random` | PRNG port |
| 200719 | no platform driver for N56AP | OP2PlatformExpert port |
| 201239 | **deadline reset after 120 s** (I2 pass) | open: see 6 |

## 6. Open items, in the order they block

1. **What the kernel waits for after CPU 0 comes up.** The deadline resets without a backtrace. Next step: let the
   deadline go through a panic that prints all kernel threads' stacks, boot once (40 s), read where the boot thread
   waits (expected: root device; possible: a hang).
2. **No crypto provider.** On an iPhone `corecrypto.kext` registers SHA/AES/HMAC; here `g_crypto_funcs` is NULL
   (`lib/libcc_kext.a` is only the compiler runtime). The PRNG is covered; code signing, `/dev/random` writes and
   anything using SHA1/SHA2 through libkern will fail. Needed before iOS userland (I6+).
3. `OP2InterruptController.cpp` not ported: no I/O Kit interrupts for drivers (handover item 2).
4. Identity: device tree and platform expert still say N56AP / iPhone7,1; the plan says N66 (iPhone 6s Plus).
5. `lib/libfirehose_kernel.a` is 4903's; iOS 15's logd will need one built from libdispatch-1325.
6. SMP (I9): AP entry code from iOS 12's `start.s`; `cpus=1` until then.
7. No performance counters (`kpc.c` is the "none" variant).

## 7. Before anything is committed

- Add to `.gitignore`: `/xnu/xnu-8020.140.41/BUILD/` (390 MB) and `/xnu/xnu-8020.140.41/bsd/kern/op2_*_blob.h`
  (generated, contain absolute paths of this Mac). The existing entries only cover the 4903 tree.
- `out/*.o`, `out/*.bin`, `out/op2-hardware.adt`, `build.log` are tracked and now hold iOS 15 builds (they were
  already modified before today); decide whether they belong in a commit at all.
- `kernel-backup/ios15-bringup/` is untracked; the HANDOVER files are never committed; run the private-data scan
  before any push. Commit/push only after the user's yes.
