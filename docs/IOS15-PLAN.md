# iOS 15 kernel: plan from clean xnu-8020 (2026-12-01)

Starting point: branch `ios15` @ 259060f = Apple's unmodified xnu-8020.140.41 in `xnu/`. The first attempt is saved on
the local branch `ios15-bringup-2026-12-01` (map: docs/IOS15-STATUS.md); pieces are taken from there **file by file,
deliberately**, never as a whole. Milestone numbers (I0-I12) are the ones in docs/IOS15-MILESTONES.md.

## Ground rules (what went wrong last time, and the fix)

1. **One step = one small commit** (after the user's yes), with what it changes and how it was checked in the
   message. Nothing piles up uncommitted.
2. **Apple's gaps apart from OP2 work.** Fixes for holes in Apple's open-source release go in their own commits and
   are proven on Apple's own BCM2837 config first. OP2 changes come after, so every diff is either "make Apple's
   code build" or "our hardware".
3. **No step without evidence**: a build that links, or a boot log line. Each step names its check up front.
4. **Make every failure readable before booting much**: the deadline panics with backtraces, so a quiet log never
   leaves us guessing.
5. docs/IOS15-STATUS.md is updated at each step (one line per step: done / evidence / commit).
6. **CPU thermal cap (the user, 2026-12-01): above 70 C the CPU clocks stay below 800 MHz.** The iOS 15 kernel has
   no clock/thermal control yet (it runs at the bootloader's clocks); when it is ported from `main` (OP2Framebuffer
   governor, OP2Battery/TSENS thermal, I9/I11) this cap is part of it, checked against TSENS in the log.
7. Safety rules unchanged: `fastboot boot` only, BCB cookie + `op2_deadline` (40 s) on every image, back up before
   editing, no flash, no push without "push".

## Phase A: build Apple's kernel as Apple would (no OP2 code)

| Step | What | Check |
|---|---|---|
| A1 | `.gitignore`: `/xnu/xnu-8020.140.41/BUILD/`, generated `op2_*_blob.h` | `git status` stays clean after a build |
| A2 | Toolchain: `tools/xcrun` opt-in `XNU_TOOLCHAIN`/`XNU_GEN_TOOLCHAIN` (Xcode 13.4.1), iOS platform (`SDKROOT=iphoneos SDKVERSION=15.0`), `availability.pl` override; a small `tools/build-ios15.sh` for any config | `main`'s iOS 12 build unaffected (xcrun unset = old behaviour) |
| A3 | Build stock **BCM2837** DEVELOPMENT (Apple's own arm64 config) | reaches link; list of errors = Apple's gaps |
| A4 | Apple-gap fixes, one commit each: firehose header, `IOBufferMemoryDescriptor` bool, pmap PPL stubs, `tunables.s`, `amcc_rorgn.c`, arm64 `kpc.c` ("no kpc"), export lists (missing symbols only) | **stock BCM2837 kernel links** = I0 done |

## Phase B: MSM8994 kernel that links (I1)

| Step | What | Check |
|---|---|---|
| B1 | MSM8994 machine config only: `MASTER.arm64.msm8994`, `MSM8994.h`, `board_config.h`, makedefs, `proc_reg.h` (from the cloud patch 05) | MSM8994 kernel links, still without OP2 drivers |
| B2 | Check the binary: platform iOS, minos 15.0, entry, segments, kernel name `mach.*` | `otool` output written into STATUS |

## Phase C: first boot (I2)

| Step | What | Check |
|---|---|---|
| C1 | Shim: 8020 `boot_args` (608-byte command line), `mkadt.py --nvram` (empty NVRAM bank, opt-in) | static asserts; device tree for `main` unchanged |
| C2 | Early platform: ramoops console, 4 KB pages, IMEM/PS_HOLD maps, `op2_deadline` (40 s) **panicking with backtraces**, `msm8994_panic_reset` | builds |
| C3 | Known boot blockers from attempt 1, each its own commit: kalloc_type zone cap, crypto guard for the platform UUID, PRNG (iOS 12's `op2_prng` on 8020's cckprng API), minimal `OP2PlatformExpert` + match entries | builds |
| C4 | Boot. | kernel lines in the kept log, back in TWRP by the deadline **with a backtrace** = I2 |

## Phase D: interrupts and the first wait (I3, start of I5)

| Step | What | Check |
|---|---|---|
| D1 | GICv2 + virtual timer through `sleh_irq` (cloud patch 07) | ticks keep coming (not only 4), scheduler runs |
| D2 | Read the deadline backtrace: where does the boot thread wait after CPU 0? | named in STATUS |
| D3 | `OP2InterruptController` on 8020's IRQ path, `OP2CPU`, `OP2Watchdog`, `op2_keeplog` | I/O Kit interrupts for drivers |

## Carrying iOS 12 code over (import test, docs/IOS15-IMPORT-TEST.md)

16 of `main`'s OP2 driver files compile on 8020 unchanged, 3 need a few lines, HFS needs a first fix to show its
size, the pthread kext is dropped (8020 has it built in), and the drivers link without iOS 12's changes to Apple
files. So from Phase D on: **drivers are copied from `main` as they are and fixed minimally**; the real work is
re-placing iOS 12's hooks in Apple's files (45 files carry them), **one feature at a time**, each when its milestone
needs it.

## Phase E onwards (unchanged order from IOS15-MILESTONES.md)

I4 USB console -> I5 platform expert complete (RTC, identity N66) + RAM-disk root -> I6 HFS + AMFI stub -> I7 eMMC ->
I8 launchd/keystore/watchdog -> I9 SMP + display + touch -> I10 GPU -> I11 Wi-Fi/RTC/BT -> I12 sapd.
Known before I6: **a crypto provider** (corecrypto.kext's role; SHA/AES for code signing) and a firehose library
for iOS 15's logd (libdispatch-1325).

## Progress

| Step | Status | Evidence | Commit |
|---|---|---|---|
| A1 `.gitignore` for the 8020 tree | done | `git check-ignore`: BUILD/, 3 blob headers, 2 Wi-Fi headers ignored; 0 tracked files hidden; sources not ignored | 17fd304 |
| A2 toolchain: `tools/xcrun` opt-in, `availability.pl` override, `tools/build-ios15.sh` | done | opt-in unset: 129/129 xcrun answers identical to before (`main` unaffected); set: clang/ld/iig/mig/... all from Xcode 13.4.1 (Apple clang 13.1.6), iPhoneOS SDK path -> iPhoneOS platform | 2df7719 |
| Fast path (user, 2026-12-01: "boot already"): A3/A4, B, C1-C3 folded into 3 commits from the saved branch | done | MSM8994 kernel links in 2:38 (platform iOS, minos 15.0); image with op2_deadline=40 + NVRAM bank | b34403a, a87716e, 3e3fdfb |
| C4 boot | **I2 pass** | logs/daily-20261201-211617.log: bootstrap, PRNG, platform expert, CPU 0 online, 3 timer ticks, deadline reset to TWRP after ~60 s (40 s + reboot) | - |
| D2 make every stop readable | done | 3 fixes: PE_halt_restart reset on panic *notifications* (cut every panic short after I/O Kit started); deadline helper printed with interrupts off (8020 panics on that); all-threads dump before the deadline panic. The dump showed kernel_bootstrap_thread waiting in ml_wait_max_cpus -> `ml_set_max_cpus` (iOS 12's ml_init_max_cpus, renamed in 8020) restored in OP2PlatformExpert | ccd0c28 |
| next stop | open | logs/daily-20261201-212433.log: Mach bootstrap done, **bsd_init** runs (MAC framework, buffers, mbufs), then `pthread kernel extension not loaded` in pth_proc_hashinit: 8020 still needs a pthread kext (iOS 12 vendored libpthread for this; needs the iOS 15 version) | - |
| pthread provider (I5 part) | done | Apple libpthread-486.100.11 kern part vendored in bsd/pthread/op2_libpthread + iOS 12-style glue (op2_pthread_*), registered lazily in pthread_init; ksyn reserve 56 bytes. Log: `OP2 pthread: libpthread-486.100.11 registered` | 8a9d83d |
| crypto without corecrypto.kext | done | iOS 12's NULL guards for AES/SHA-1/MD5/SHA-384/512 (34 functions, logged via op2_no_crypto); SHA-256 falls back to xnu's own ccsha256_ltc_di (correct results). Log: `aes_encrypt_key skipped`, tcp_init passes | 9c0fc9a |
| boot after both | **I3 pass, root wait reached** | logs/daily-20261201-221614.log: bsd_init complete (network, Skywalk self-tests, lo0), timer ticks 1-10, 29 kernel threads, then `Waiting on ... IOMedia Apple_HFS` (no root disk yet) until the 40 s deadline | - |
| I5 root device: RAM disk (test HFS+ image, rd=md0) | **I5 pass** | logs/daily-20261201-222723.log: `BSD root: md0, major 2, minor 0`, then `cannot mount root, errno = 19` (ENODEV: no HFS in the kernel yet, I6). Fix on the way: setRootMedia asserted on IOBlockStorageDriver (IOStorageFamily kext not loaded) | 9d8a256 |
| I6a built-in HFS | **root mounts** | main's HFS is Apple hfs-627.100.6 (macOS 12 / iOS 15 line, not 583.100.10 as IOS15-MILESTONES.md assumed) + 7 OP2 changes; carried over with its glue minus 4903 shims 8020 has (zone_create, vn_getpath_ext, fsioc_cas_bsdflags, task_update_physical_writes, IOMallocZero, hashdestroy, ubc_create_upl); `quota` added to the MSM8994 config as on main. logs/daily-20261201-224310.log: `hfs: mounted OP2TESTRD on device b(2, 0)`, then `exec of /sbin/launchd failed, errno 2` (the test disk has no launchd) | a1fccf2 |
| I6b user space runs (test process 1) | **pass** | userland/ios15-testinit: static PIE arm64, ad-hoc linker-signed, raw syscalls; on the test disk as /sbin/launchd (+ /dev). logs/daily-20261201-224902.log: `OP2 TESTINIT: user space runs on the iOS 15 kernel (pid 1, fd 0)`, `alive 5 s (select 0)`; 8020 without AMFI execs an ad-hoc signed binary | 15bbe91 |
| open: ~35 s before process 1 | open | init starts at ~37 s (`vm_swap_create_file failed @ 37 secs`); not the IORTC wait (published earlier). Next: one boot with DEADLINE=20 to see where the boot thread waits | - |
| I7a eMMC driver (op2_emmc from main, read-only) | **pass** | rd=emmcroot0 emmcroot=userdata emmcrw=0 rootrw=0. logs/daily-20261201-230057.log: GPT read, `partition "userdata" found: start LBA 6815744 ... (56311 MB)`, `BSD root: emmcroot0`, multi-block and DMA self-tests PASSED (DMA 4 MB in 119 ms), 33 reads, 0 failures, 0 writes. userdata holds **ext4** (Android /data), not HFS: mount fails cleanly (`unknown Volume Signature : 0`). op2_emmc_dump_stats uses kprintf (deadline path) | 908543b |
| I7b iOS 15 root on userdata | **written** | tools/mkop2root15.py -> out/ios15-userdata.dmg (12 GB raw case-sensitive HFS+, iOS 15.6 19G71, 10 GB used). /data backed up first: backup/op2-userdata-ext4-20261202.tar (343 MB, SHA-256 9f4c2a43... same on phone and Mac). First write stopped cleanly 2026-12-02 06:39 (Mac shutdown); redone 16:53-17:13 with tools/flash_userdata.py: 12288/12288 MB (5063 MB on the wire), HX verified, BCB armed, SHA-256 of the first and last 64 MB identical on phone and image. Next: boot read-only, EXTRA="rd=emmcroot0 emmcroot=userdata emmcrw=0 rootrw=0" | da9a01c |
| I6/I7 iOS 15 launchd runs from the eMMC root | **launchd starts** | bsd_init.c: root sealedness (FSIOC_KERNEL_ROOTAUTH) not required on MSM8994 (HFS root, no signed APFS snapshot; `rootvp not authenticated` before). logs/daily-20261202-172825.log (read-only boot): `hfs: mounted iOSRoot`, launchd `hello`, `Darwin Bootstrapper Version 7.0.0 ... libxpc_executables-2236.140.2`, `entering ondemand mode`, `Doing boot task: fsck`, then launchd's own panic `boot task is not a platform binary (fsck, /sbin/fsck)`; 16 SHA1 calls skipped before it. Next: AMFI stub (platform binaries, main's op2_amfi.c) + a real SHA-1 (crypto provider) | 75db957 |
| AMFI stub (end of I6) | **launchd passes fsck** | main's op2_amfi.c (AMFI/Sandbox/Quarantine MAC policies; signed code -> CS_PLATFORM_BINARY), with 8020's extra `platform` argument in vnode_check_signature (0 warnings). Registered in kernel_bootstrap right after vnguard, before machine_lockdown: mac_policy_list is SECURITY_READ_ONLY_LATE in 8020, registering from bsd_init (as on main) faulted. logs/daily-20261202-175213.log: fsck runs (skips itself), then mount-phase-1: `mount_hfs: Read-only file system` (our emmcrw=0 rootrw=0) and the preboot firmware mount (`/private/preboot/<hash>/usr/standalone/firmware`, no APFS preboot volume) fail -> exit(77) -> launchd panics. Next: first read-write boot (needs the user's OK), then the preboot mount | d702b32 |
| first read-write boot | **/ remounts rw**; preboot fix prepared | logs/daily-20261202-175916.log (emmcrw=1 rootrw=1): mount-phase-1 now remounts `/dev/disk0s1 on / (hfs, local, noatime)`; still fails on `/private/preboot/<boot-manifest-hash>/usr/standalone/firmware -> /usr/standalone/firmware - Operation not permitted` (our HFS root has an empty /private/preboot; the hash is mkadt's SHA-384("oneplus2 boot manifest")). mkop2root15.py: new tweak_preboot (copy of /usr/standalone/firmware at that path) + `--tweak-only`, applied to out/ios15-userdata.dmg on the Mac. Needs a rewrite of userdata (~20 min) | bf91ee4 |
| entitlements (AMFI stub, part 2) | **launchd runs its boot tasks** | iokit/Kernel/arm/OP2Entitlements.cpp: the amfi_t interface (registered before lockdown) + an OSEntitlements object per signature (XML entitlements -> OSUnserializeXML), CoreEntitlements queries evaluated on it; op2_amfi's vnode_check_signature attaches it. logs/daily-20261202-184213.log (read-write): mount-phase-1 (bindfs entitlement), data-protection, finish-obliteration, commit-boot-mode, mount-phase-2, init-with-data-volume, MSUEarlyBootTask, fips, then keybag: `MKB_INIT: FATAL KEYBAG ERROR: failed to load system bag` -> clean reboot into recovery (sync, /usr/standalone/firmware unmounted, hfs unmount, MACH Reboot). Next: AppleKeyStore stand-in (main's OP2KeyStore.cpp, milestone I8) | 504c7cc |
| keystore (I8 part) | **keybag passes** | main's OP2KeyStore.cpp (AppleKeyStore + user client, unchanged) and a stand-in /private/var/keybags/systembag.kb (mkop2root15.py tweak_keybag: iOS 15's keybagd reads it after AKS says the bag is loaded; no effaceable storage -> "No Crypto" plist with KeyBagKeys). userdata rewritten (12288 MB, HX, BCB). logs/daily-20261202-193023.log: `DONE MKB_INIT`, then usermanagerd (absent), dirs_cleaner, xpcroleaccountd, init_featureflags, auearlyboot, tzinit, finish-restore, finish-demo-restore, sysstatuscheck, prng_seedctl, then launchd_cache_loader: `abort: Unable to find AMFI` (no AppleMobileFileIntegrity IOService) -> launchd panics. Next: AMFI IOService + user client | b4db5d6, 998d2da |
| AMFI IOService (I8 part) | **early boot complete, daemons run** | iokit/Kernel/arm/OP2AMFIService.cpp: AppleMobileFileIntegrity IOService on IOResources + user client accepting every selector (logs "OP2 AMFI-UC:", 100 max). logs/daily-20261202-194232.log: launchd_cache_loader `sel 6 arg0 1 in 1/20` (launchd.plist cdhash) -> `is trusted`, `Cache sent to launchd successfully`, launchd `Early boot complete. Continuing system boot.`; keybagd, cfprefsd, powerd, mediaserverd, distnoted, geod, securityd, coreduetd, mobileassetd, mDNSResponder, fseventsd, tccd, analyticsd ... start; 245 user threads in the thread dump, no crash lines; ended by the 40 s deadline. Next: longer deadline to see what iOS 15 does after 40 s (I8 exit = 10 min) | - |
| watchdogd (I8 part) | **watchdogd checks in, no longer crashes** | (1) IOWatchdog match entry (OP2Watchdog.cpp was built but never matched on 8020). (2) kern_exit.c `OP2 CRASH:` line per crash (signal, exception, code, exit reason, 4 user PCs, shared-cache slide via osfmk helper op2_shared_region_slide; 40 max): watchdogd was SIGTRAP from its own assert, no IOService with IOPropertyMatch {IOPMUPrimary: 1}. (3) iokit/Kernel/arm/OP2PMU.cpp: stand-in publishing IOPMUPrimary = 1, setProperties accepts IOPMUBootStage / IOPMUBootAppName (all watchdogd does with it), no hardware. logs/daily-20261202-202237.log: `OP2 WDT: watchdogd check-in sel 0`, `OP2 PMU: boot stage 255`, 0 watchdogd crashes in 120 s. Still crashing: mediaserverd (SIGSEGV at 0x388, under CoreAudio), lsd + backboardd (uncaught C++ exception -> abort), locationd (abort) | - |
| mediaserverd (I8 part) | **mediaserverd stays up** | OP2 CRASH line now names the file of each PC (fill_procregioninfo + vnode name, `file+0xoffset`): mediaserverd's SIGSEGV was /Library/Audio/Plug-Ins/HAL/VirtualAudio.plugin +0x1b55c8, NULL 'vdef' (default virtual audio device). OP2NullAudio (main's silent output, userland/op2audio/build-ios15.sh, iOS 15.0) installed by mkop2root15.py tweak_audio: loads, but iOS 15's VirtualAudio still crashed (it builds devices from audio ports). VirtualAudio moved to HAL.op2-off (user: "disable it"). op2_amfi logs audio plug-ins that load. logs/daily-20261202-214328.log (2nd boot after rewrite; the 1st is slow, first-boot work): OP2NullAudio, BTAudioHALPlugin, AppleUSBAudio, AppleTimeSyncAudioClock load; mediaserverd pid 29 up all 120 s, 0 crashes; 260 user threads. Still: SpringBoard, profiled abort (uncaught C++ exception, libc++abi) | - |
| C++ / NSException aborts (I8 part) | **cause found: no display** | kern_exit.c reads the Crash Reporter annotations (__crash_info: message, message2) of libc++abi, CoreFoundation, libsystem_c, Foundation, libdispatch from the dying process (iOS 15.6 19G71 cache addresses + slide). logs/daily-20261202-215722.log: SpringBoard (3x) `terminating with uncaught exception of type NSException`, CoreFoundation: `NSInternalInconsistencyException, reason: 'we expect a mainDisplayConfiguration - CADisplayClass: CADisplay, mainDisplay: (null)'`. No display service on iOS 15 yet (OP2Framebuffer / AppleCLCD = I9). The boot before (logs/daily-20261202-215454.log) had no crash at all in 120 s: SpringBoard does not always get that far in 2 minutes | - |
| I9 D1 IOSurface stand-in | **registered; iOS 15 limits call answered** | main's OP2Surface.cpp/.h (IOCoreSurfaceRoot + IOSurfaceRootUserClient) with: 8020's IOMallocZeroData guard, GPU-pool stubs (OP2GPU not ported; only used with metal>=2), every user-client call logged ("OP2 SURF-UC:", 150 max, op2surflog=0 off). logs/daily-20261202-220606.log: `IOCoreSurfaceRoot registered`; backboardd `sel 13 ... out 0/24 -> 0x0` (limits, same 0x18 bytes as iOS 12); no surface created yet: nothing draws without a display (SpringBoard still aborts on mainDisplay null). Next: D2 display service | - |
| I9 D2 display service | **SpringBoard passes the main-display check** | main's OP2Framebuffer.cpp (+ apple_logo.h, op2_rpm.h, OP2GPU.h) as is, with: CPU boost/governor off on iOS 15 (op2_cpu_boost returns first; no thermal thread yet; CPU at LK's 768 MHz, user's cap), stubs for op2_home_button_post (D5), op2_threaddump_start, OP2GPU::getInstance (NULL -> AGXAccelerator NotReady), every user-client call logged ("OP2 FB-UC:", 200 max, op2fblog=0 off), deadline stats dump printf -> kprintf (8020 panicked "Console I/O from interrupt-disabled context" in the 120 s deadline). AppleCLCD matched on /arm-io/disp0. User: Apple logo + timed progress bar on the panel. logs/daily-20261202-222053.log: backboardd SwapBegin (sel 4) x81, SwapEnd (sel 5, 792 bytes, iOS 12: 1132) x4, SwapWait 6, notifications 72, sel 52 x76, 50/68/73/74/79/84/8; IOSurface create/lock out 3936 bytes (iOS 12: 2664); FB STATS presents=23 shown=2; no SpringBoard crash; ends at the deadline. Still: iconservicesagent nil NSURL path, profiled PCDistributedLock (/var/mobile), installcoordinationd | - |
| I9 D2 15-minute run | **iOS 15's migration screen on the panel; activation migration fails** | logs/daily-20261202-224520.log + camera logs/cam/run-20261202-222932 (frame every 30 s): Apple logo + iOS 15's data-migration progress bar (backboardd, BKSDisplayProgressIndicator; SpringBoard waits for migration), bar ~70 % at 14.5 min. 257 frames presented, rising each minute. TE self-test: no usable TE, tear check off (slight tearing, user). mobileactivationd crashes repeatedly: "Data migration failed." (underlying error cut at 200 chars). Also profiled, iconservicesagent, locationd (CLSqliteDatabase handleSqlError), nearbyd. Committed 2825b46 | 2825b46 |
