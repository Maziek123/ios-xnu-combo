# iOS 12 on OnePlus 2

Apple **iOS 12.5.7** (`16H81`, built for the iPhone 6 Plus, `n56ap`) running on a **OnePlus 2** (`ONE A2003`,
Qualcomm Snapdragon 810 / MSM8994) through a custom port of Apple's open-source XNU kernel. The phone boots from
Qualcomm's own bootloader into a small shim, XNU takes over, mounts a real HFS+ root on the eMMC, and runs
launchd, backboardd and SpringBoard to the Lock Screen and Home Screen.

The kernel is in this repository, `xnu/xnu-4903.270.47` (the whole tree, about 4,200 files; first taken from
[Veerhooda/xnu](https://github.com/Veerhooda/xnu), do not clone that over it): one clone of this repo is enough.

**iOS 15:** the port of iOS 15.6 on xnu-8020.140.41 (from 2026-12-01) is on the
[`ios15` branch](https://github.com/Maziek123/ios-xnu-combo/tree/ios15), with its own README. This branch is the
iOS 12 port.

---

## Status (2026-11-29)

| Area | State | Evidence |
|---|---|---|
| Boot | LK `boot.img` → shim → XNU → launchd → SpringBoard, Lock Screen and Home Screen | every round in `logs/` |
| CPU | 4 × Cortex-A53 with thermal management (TSENS, throttle at 70 °C, cutoff at 90 °C); idle governor: 768 MHz after 2 s without touches or frames, 1536 MHz on the next one (`op2gov=0` off). Under load the throttle still flaps at 70 °C | `OP2 TOP:`, `OP2 GOV:` lines |
| Storage | SDHCI eMMC 5.0, multi-block reads (CMD18) with a boot self-test, journaled HFS+ root | `OP2 eMMC MULTI: … fails=0` |
| Display | MDP5 command-mode panel (JDI JD35695), double-buffered (`op2fb_double`, default on), SwapWait honoured; block downsampler 1242×2208 → 1080×1920, ~8 ms per present. **No tearing**: the panel's TE signal gates each transfer (tear check, `op2te=0` off) and the boot progress bar is drawn into the back buffer. With TE, kicks are 33.4 ms apart, so the panel shows at most 30 fps for now | `OP2 FB TE:`, `OP2 FB PERF:` lines |
| Input | Synaptics S3320 touch; Home = a touch starting on the bottom strip (x 330-750 of 1080), sent once through `OP2Buttons`; touches and Home reach backboardd only (every other HID client gets an empty queue of its own); a tap on a sleeping screen wakes and opens the lock screen (`op2wakeunlock=0` off); iOS's display-sleep request is answered with a wake, so the lock screen never freezes (`op2nosleep=0` off); 5 quick Home presses on a stuck screen, or a frozen-UI watchdog, restart backboardd (`op2respring=0`, `op2freeze=0`). No synthetic input otherwise (`op2_autoinput=0`) | `OP2I2C: Home key`, `OP2 FB: display sleep answered` lines |
| **GPU (Adreno 430)** | **Composites the UI on the hardware** (`metal=3`), ~43 fps rendered. The kernel installs the GPU userland (`OP2Metal.bundle`, `/usr/local/lib/op2mtl.dylib`) before launchd (`op2gpu_sync=0` off): the rootfs on the phone had neither, so until 2026-11-29 iOS drew on the CPU (backboardd 200%+, 30 fps) and crashed leaving apps. Three QuartzCore pipelines are not on the GPU yet (`downsample_4`, `narrow_blur_23`, an uber variant): blurred backgrounds come out black or slow. The SpriteKit test game is still blank | `OP2 SHELL: GPU userland: 4 of 4`, `G GPU rendering through op2mtl` |
| **USB serial + shell** | CDC-ACM live kernel log (works). The root `dash` shell (job control, toybox applets) needs op2shell on the phone: not there now, and not buildable on the new Mac yet (its dash/toybox/dropbear builds and SSH key were lost on 2026-11-28) | [docs/USB-CONSOLE-PLAN.md](docs/USB-CONSOLE-PLAN.md) |
| **USB Ethernet + SSH** | Composite CDC-ECM (`ue0` 192.168.7.2), `ping` works; dropbear SSH (exec, `scp -O`, pubkey auth) also needs op2shell, as above | [docs/USB-CONSOLE-PLAN.md](docs/USB-CONSOLE-PLAN.md) |
| Battery | `OP2Battery` (PMI8994 → `IOPMPowerSource`): percentage from the fuel gauge's SOC register (unverified; it jumps while charging); the voltage is not measured but computed from it (3600 + 6 × percent mV) | `OP2Battery: soc` lines |
| **Internet over USB** | Through the Mac's NAT: configd makes `ue0` primary, DNS + HTTP verified from the phone ([setup](docs/SETUP.md)) | `op2net example.com` → `200 OK` |
| Safari | Loads sites over HTTPS with JavaScript (JIT on): Google, Wikipedia, YouTube, apple.com (heavy sites still rough) | photos on the phone |
| **Wi-Fi (QCA6174 on PCIe)** | **iOS uses it: Safari over Wi-Fi**, networks chosen on the phone (`wifi=12`, a page at `http://127.0.0.1:8080`); fast.com 8 Mbit/s down, 21 up. Still 802.11g rates, polled; no status-bar icon yet ([docs/WIFI.md](docs/WIFI.md)) | `OP2 WIFI: 8: STEP 8 PASS` and `op2netd: wl0 published` |
| Bluetooth (same chip, over a UART) | Steps 1 and 2 ([docs/BLUETOOTH-AND-RTC.md](docs/BLUETOOTH-AND-RTC.md)): the UART runs, but the chip sends nothing after our reset, by itself or to Qualcomm's and HCI's first commands | `OP2 BT: RESULT` |
| Not working yet | Bluetooth (no answer from the chip), the Wi-Fi icon and Settings' Wi-Fi switch (iOS's own `wifid` sees no Wi-Fi hardware: Settings shows Wi-Fi "Off" while it works), RTC at boot (step 1 reads it; the clock starts at a fixed date until iOS gets network time; [docs/BLUETOOTH-AND-RTC.md](docs/BLUETOOTH-AND-RTC.md#clock-rtc)) | [docs/NEXT-PLAN.md](docs/NEXT-PLAN.md) |
| Known issues | blurred backgrounds (lock-screen wallpaper when dimmed, the shut-down screen) black or slow; syslogd uses a full core from the UI's start; `assistivetouchd` SIGSEGV in IOKit when AssistiveTouch is on; logd SIGSEGV, itunescloudd SIGABRT; a few half-black frames as the UI first appears | [CLAUDE.md](CLAUDE.md) |

GPU stages G0-G5 (kernel driver, command-processor blits, shader compiler, first draw, what CoreAnimation needs,
SMMU translation, Metal on the Adreno), measured on the phone: [docs/GPU-PLAN.md](docs/GPU-PLAN.md). Wi-Fi step by step:
[docs/WIFI.md](docs/WIFI.md). Bluetooth and the clock: [docs/BLUETOOTH-AND-RTC.md](docs/BLUETOOTH-AND-RTC.md).

---

## How a test round works

Our unit's volume/power buttons are broken, so nothing here relies on them (a unit with working buttons
behaves the same). Every boot is a RAM boot of a freshly built image, with a software deadline that resets
the phone back into TWRP, where the kernel log is pulled from ramoops. While it runs,
`screen /dev/cu.usbmodem* 115200` shows the live kernel log over USB. With op2shell on the phone (not there now)
the same port gives a root shell (`op2#` prompt), and SSH works over USB (`ssh root@192.168.7.2`, the Mac side set
to 192.168.7.1 first — see [docs/USB-CONSOLE-PLAN.md](docs/USB-CONSOLE-PLAN.md)). To see the screen itself during a
round, `tools/camgrab/grab.sh` saves frames from an iPhone camera app on the Mac (Iriun or Camo).

```bash
bash tools/round.sh                 # build kernel + boot image, RAM-boot, wait for the reset, save the log
DEADLINE=300 bash tools/round.sh    # shorter run
cat logs/last-summary.txt           # summary; full logs in logs/daily-*.log
```

* `tools/build-daily.sh` builds the kernel and `out/xnu-boot.img`; the boot-args live there, in one place (`EXTRA=` appends; reference table in [docs/SETUP.md](docs/SETUP.md#51-boot-arguments)).
* `tools/boot-daily.sh` re-arms the recovery cookie and `fastboot boot`s the image. It never flashes.
* `tools/pull-log.sh` pulls `/sys/fs/pstore/console-ramoops-0` and writes the summary.
* `tools/rootfs-journal.sh` rebuilt and flashed the whole journaled rootfs; its source images were lost on
  2026-11-28, and the kernel now installs the GPU userland and op2netd itself at boot.

### Safety rules (the phone is hard to recover)

* Never `fastboot flash`. Boot only with `fastboot boot out/xnu-boot.img`.
* Keep the recovery (BCB) cookie armed so every reset lands in TWRP; `tools/boot-daily.sh` does it.
* Every boot image carries `op2_deadline` — the hardware watchdog strands the phone, so the software deadline is
  the only way out of a hang.
* Do not raise CPU voltages beyond the stock values used by `op2_cpu_boost`.

---

## Building the stacks

```bash
bash tools/mesa-host.sh             # Mesa + AIR front end for this Mac (out/mesa-host): air2nir, ir3_compiler
bash tools/ca-sweep.sh              # every QuartzCore function through AIR -> NIR -> ir3 for the A430
bash tools/ca-compile-captured.sh   # CoreAnimation's real pipelines, with the constants captured on the phone
bash tools/mesa-ios.sh              # Mesa + freedreno cross-built for iOS 12 (out/mesa-ios): op2mtl.dylib, air_run
make -C userland/op2gpu test        # the CP blit library against its fake GPU
```

Getting a program onto the phone and started:

* `tools/op2hfs.py` reads and rewrites files on the HFS+ userdata partition in place over adb (TWRP has no hfsplus).
  It cannot grow a file.
* iOS 12's launchd reads its jobs only from `/System/Library/Caches/com.apple.xpcd/xpcd_cache.dylib`.
  `tools/xpcd-cache-add.py` adds a job to that cache without changing the file's size (boot-arg
  `launchd_unsecure_cache=1` lets launchd accept it). A plist dropped into `LaunchDaemons/` alone is ignored.
* `tools/fc-from-log.py` turns OP2Metal's function-constant capture lines (boot with `metal=2`) into compiler input.

Host requirements: macOS (built on an Intel Mac with macOS 13.6 since 2026-11-29; Apple Silicon before), Xcode 10.3 at
`~/xcode-10.3` (its iPhoneOS 12.4 SDK and libc++ headers; override with `XCODE_ROOT`), the Command Line Tools, Python 3,
`adb`/`fastboot`, and LLVM's `ld.lld` and `llvm-objcopy` for the shim (MacPorts `clang-15` and `llvm-15`; Homebrew's
`llvm` works too). The Mesa scripts need hakios's Mesa tools in `reference/hakios-xnu-kernel/tools/mesa`
(hakios-xnu-kernel commit `02a3784c`, its `metal/tools/mesa`; not in this repository); Mesa's build tools (meson,
ninja, bison 3.8) are installed by the scripts into `out/`, not system-wide. op2netd's host test needs OpenSSL
(MacPorts `openssl`).
`sh`/`dash`/`toybox`/`dropbear` userland pieces: `bash tools/build-toybox.sh`, `bash tools/build-dropbear.sh`,
then `bash tools/build-op2shell.sh` (embeds everything + your `~/.ssh/id_ed25519.pub`; `--install` in TWRP).
See [docs/SETUP.md](docs/SETUP.md) for the full replication guide (file placement, build order, loop).

---

## Repository layout

* [`shim/`](shim/) — bare-metal boot shim between Qualcomm LK and XNU.
* [`tools/`](tools/) — build, boot, log, rootfs, Mesa and GPU test tooling (see above).
  * [`tools/mesa-op2/`](tools/mesa-op2/) — our patches on top of Mesa and the AIR front end (iOS 12 AIR, `air_run` options).
  * [`tools/ios-iokit/`](tools/ios-iokit/) — the few IOKit user-client declarations the iOS SDK lacks headers for.
  * [`tools/games/`](tools/games/) — build scripts for native userland games (`build-2048.sh`).
* [`userland/OP2Metal/`](userland/OP2Metal/) — the Metal plug-in shell iOS loads for our GPU; also captures function constants.
* [`userland/op2gpu/`](userland/op2gpu/) — command-processor blit library, fake GPU, phone probe.
* [`userland/games/`](userland/games/) — native UIKit games for iOS 12 (`2048`).
* [`docs/`](docs/) — [setup/replication guide](docs/SETUP.md), [doc index](docs/README.md),
  [USB serial/shell/Ethernet/SSH](docs/USB-CONSOLE-PLAN.md), [GPU plan and results](docs/GPU-PLAN.md),
  [audit](docs/AUDIT-2026-11-11.md), [how it boots](docs/HOW-IT-BOOTS.md),
  [kernel changes](docs/OP2_KERNEL_CHANGES.md), [hacks](docs/HACKS.md), [Wi-Fi](docs/WIFI.md),
  [Bluetooth and RTC](docs/BLUETOOTH-AND-RTC.md), history.
* `history/` — private by design (AI chat transcripts, session prompts); gitignored, never pushed.
* [`tools/camgrab/`](tools/camgrab/) — frames of the phone's screen from an iPhone camera app (Iriun, Camo), and a
  tool that finds the frames that change.
* [`userland/op2shell/`](userland/op2shell/) — the root-shell/SSH launcher (dash+toybox+dropbear+scp).
* `tools/env.sh` — shared host paths (`XCODE_ROOT`, SDKs); every build script sources it.
* [`CLAUDE.md`](CLAUDE.md) — short working notes: current state, loop, rules.
* `kernel-backup/` — copies of kernel sources before risky edits.
* Not in the repository: `reference/` (peer trees such as the hakios checkout), `logs/`, `backup/`, `history/`, the
  Wi-Fi firmware, and build output (`out/` except the shim's few tracked objects, `xnu/.../BUILD/`, boot images).
  `research/` (notes, the phone's device tree) and the kernel tree `xnu/` are in it.

---

## Credits and licences

* **Apple** — XNU (`xnu-4903.270.47`), under the Apple Public Source License 2.0.
* **[oosexgang/hakios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel)** and **hakios-metal** (MIT) —
  the AIR (Metal) front end for Mesa, the libdrm stand-in, `air_run`, and the GPU layer `userland/op2gpu` is
  adapted from. Their licence is kept as `userland/op2gpu/LICENSE-hakios`. The RTC step 2 design (RTC + saved
  offset, never backwards; build time as the floor) follows HakiOS's commits `6d5139e9` and `5cfba6b0`.
* **[Mesa](https://mesa3d.org)** (MIT) — freedreno, ir3, NIR. Fetched and patched at build time, not vendored.
* **Linux / Qualcomm's KGSL** (GPL, in the OnePlus kernel source) — read as the reference for the A430 bring-up sequence.
* **Linux ath10k** (ISC) — the copy-engine, diagnostic-window and BMI code in `OP2Ath10k.cpp` is ported from
  `drivers/net/wireless/ath/ath10k`; the Atheros/Qualcomm copyright lines and the ISC permission notice are kept in
  that file. The PCIe and Wi-Fi power sequences were read from Qualcomm's `pci-msm.c` and `cnss.c` (GPL, OnePlus
  kernel source).
* **[dipa-studio/ios-sweet](https://github.com/dipa-studio/ios-sweet)** — the method this port started from.
