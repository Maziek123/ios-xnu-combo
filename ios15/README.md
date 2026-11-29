# iOS 15 bring-up (started 2026-11-29)

Target: iOS 15.8.8 (19H422) userland of the iPhone 6s Plus (`n66`, iPhone8,2: same 1242x2208 screen, A9 = ARMv8.0
like the OnePlus 2's A53/A57) on the OnePlus 2, with Apple's open-source XNU of the same era.

- `xnu-8020.140.41/`: Apple's XNU as released (github.com/apple-oss-distributions/xnu, tag `xnu-8020.140.41`,
  commit 27b03b3), unmodified so far. OP2 changes get carried over from `../xnu/xnu-4903.270.47` step by step;
  back up a file before editing it, as for the iOS 12 kernel.
- Not here yet: Apple's HFS+ source (`hfs-583.100.10`) and the iOS 15 IPSW (5.4 GB): downloaded only when needed.

Milestone 1: the iOS 15 kernel printing on the USB console (shim/ADT, MSM8994 machine config, GIC/timer, 4 KB
pages, USB console, deadline, kept log). Milestone 2: HFS+ root on userdata mounted, launchd running its boot tasks.
The iOS 12 port stays as it is in `xnu/`; same safety rules (fastboot boot only, BCB cookie, op2_deadline).
