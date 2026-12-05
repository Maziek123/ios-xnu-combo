# Import test: the iOS 12 port's xnu files on xnu-8020 (2026-12-01)

Question: how much of `main`'s iOS 12 kernel work (xnu-4903) carries over to xnu-8020 as it is?

Setup: test branch `ios15-import-test` (worktree outside the repo), based on the saved branch
`ios15-bringup-2026-12-01` (the only 8020 tree that builds). Exact lists from git blob hashes against Apple's
xnu-4903.270.47 tag: the iOS 12 port **added 161 files** and **modified 66 Apple files**. All added files not already
there in an 8020-adapted form (150) were copied unchanged from `main` and registered in the build lists as on `main`
(including the built-in HFS flags and `op2_hfs` option). The 66 modified Apple files were not copied (they would
replace 8020's core with 4903's). Build: Xcode 13.4.1, `make -k`, then a second build without the failing files to
reach the link.

## Result 1: compiling (unchanged code, warnings allowed as for the whole kernel)

| Compiles as is | Fails |
|---|---|
| OP2Framebuffer, OP2Digitizer, OP2GPU, OP2Battery, OP2I2C, OP2Wifi, OP2Ath10k, OP2Wifid, OP2KeyStore, OP2Scaler, OP2InterruptController, op2_emmc, op2_rpm, op2_wlan, op2_amfi, op2_pthread_init | see table below |

| Fails | Root cause | Effort |
|---|---|---|
| `OP2Surface.cpp` (24 errors) | line 76 defines `IOMalloc_internal`, a macro in 8020; the other errors follow from it | likely 1 fix |
| HFS, 40 files | all stop at `op2_hfs_compat.h:104` (`zone_create` declared static, 8020 has it public); more will follow | 1 fix to see the rest |
| `op2_usb.c` (7) | process-group API changed: `proc_pgrp`, `pgfind`, `proc_session` | small |
| `op2_shell_sync.c` (2) | `_MALLOC`/`_FREE` removed in 8020 (`kalloc_data`/`kfree_data`) | small |
| `op2_snapshot.c` (2) | `pmap_extract` removed | small |
| `op2_pthread_support.c`, `op2_pthread_synch.c` | pthread was a kext in 4903; 8020 has it built in, callback interface changed | **drop** (not needed) |

## Result 2: linking (failing files left out)

35 undefined symbols, none of them from Apple code:
- 27 are pthread-kext glue (`bsdthread_*`, `psynch_*`, `workq_*`) -> gone when the pthread files are dropped.
- 8 are OP2 functions defined in the three OP2 files that did not compile (`OP2Surface.cpp`: `op2_surface_*`,
  `op2_carveout_alloc_slot`, `OP2Surface::kernelAddress`; `op2_shell_sync.c`: `op2_respring`, `op2_shell_status`;
  `op2_snapshot.c`: `op2_temp_max`, `op2_temp_throttled`, `op2_threaddump_start`).

So the drivers do **not** depend on iOS 12's changes to Apple files to link.

## Result 3: the other direction (Apple files calling into OP2 code)

45 of the 66 modified Apple files carry OP2 code (hooks, traces, workarounds); 21 are generic fixes without OP2
markers. Without them the drivers build, but whatever those hooks trigger does not happen (examples:
`bsd_init.c` starting the shell sync before launchd, `kern_exit.c`/`kern_exec.c` exit and spawn rings,
`IOUserClient.cpp` the wifid/HID traces, `sys_generic.c` ioctl traces, `vfs_syscalls.c` `op2_kernel_mkdir`).
Largest: pe_identify_machine.c (82 OP2 lines), sleh.c (77), kern_exit.c (60), systemcalls.c (56), IOUserClient.cpp
(51), start.s (46, the SMP entry), pe_serial.c (31), prng_random.c (28). Several of these were already re-done for
8020 on the saved branch (pe_identify_machine, sleh, pe_serial, prng_random, arm_init).
iOS 12 also changed `libkern/crypto/corecrypto_{sha1,sha2,aes,md5}.c`: worth reading for the missing crypto provider.

## What this means for the plan

Carrying the drivers over is mostly mechanical: 16 compile unchanged, 3 need a few lines, HFS needs a first fix to
see its real size, pthread goes away. The real porting work is in the hooks inside Apple's files (result 3), which
have to be re-placed by hand in 8020's versions of those files, one feature at a time. Compiling is not working:
none of this has run on the phone yet.
