# iOS on OnePlus 2

Apple **iOS 12.5.7** (`16H81`, built for the iPhone 6 Plus, `n56ap`) running on a **OnePlus 2** (`ONE A2003`,
Qualcomm Snapdragon 810 / MSM8994) through a custom port of Apple's open-source XNU kernel. The phone boots from
Qualcomm's own bootloader into a small shim, XNU takes over, mounts a real HFS+ root on the eMMC, and runs
launchd, backboardd and SpringBoard to the Lock Screen and Home Screen.

The kernel is in this repository, `xnu/xnu-4903.270.47` (the whole tree, about 4,200 files; first taken from
[Veerhooda/xnu](https://github.com/Veerhooda/xnu), do not clone that over it): one clone of this repo is enough.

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
| **Wi-Fi (QCA6174 on PCIe)** | **iOS uses it: Safari over Wi-Fi**, networks chosen on the phone (`wifi=12`, a page at `http://127.0.0.1:8080`: join, details, per-network IPv4/DNS settings); fast.com 8 Mbit/s down, 21 up. Scan, join, WPA2, DHCP, then `wl0`, a network interface iOS routes through, all encrypted by the chip. Still 802.11g rates, polled; no status-bar icon yet ([below](#wi-fi-bring-up-step-by-step)) | `OP2 WIFI: 8: STEP 8 PASS` and `op2netd: wl0 published` |
| Bluetooth (same chip, over a UART) | Steps 1 and 2 ([below](#bluetooth-bring-up)): the UART runs, but the chip sends nothing after our reset, by itself or to Qualcomm's and HCI's first commands | `OP2 BT: RESULT` |
| Not working yet | Bluetooth (no answer from the chip), the Wi-Fi icon and Settings' Wi-Fi switch (iOS's own `wifid` sees no Wi-Fi hardware: Settings shows Wi-Fi "Off" while it works), RTC at boot (step 1 reads it; the clock starts at a fixed date until iOS gets network time; [below](#clock-rtc)) | [docs/NEXT-PLAN.md](docs/NEXT-PLAN.md) |
| Known issues | blurred backgrounds (lock-screen wallpaper when dimmed, the shut-down screen) black or slow; syslogd uses a full core from the UI's start; `assistivetouchd` SIGSEGV in IOKit when AssistiveTouch is on; logd SIGSEGV, itunescloudd SIGABRT; a few half-black frames as the UI first appears | [CLAUDE.md](CLAUDE.md) |

Between 2026-11-14 and 11-16 another AI agent worked on this tree. Its SpringBoard injection (a 2048 game inside
SpringBoard, a passcode-lockout bypass, scripted input) left the phone slow and locked out; it was removed on
2026-11-17 and the claims it added to these docs (2 ms bilinear downsampler, "all apps fully functional",
`op2fb_client_ui=1` required) were wrong and have been corrected. The standalone 2048 app (`userland/games/2048`)
is kept but has not been re-verified.

### GPU bring-up, stage by stage

Everything here was measured on the phone; the details and logs are in [docs/GPU-PLAN.md](docs/GPU-PLAN.md).

| Stage | Result |
|---|---|
| **G0** kernel driver | Command processor really executes (it never had: it was "halted" with the wrong bits), GPU SMMU set up through TrustZone (SMC `restore_sec_cfg` after a secure page-table pool), core clock voted through the RPM, memory-write fences, hang detection and recovery. 1000/1000 checked submissions, 1000-submission burst through a ring wrap. |
| **G1** command-processor blits | Userland library [`userland/op2gpu`](userland/op2gpu) (fill and copy byte-exact on the phone, same hash as the host's fake GPU). |
| **G2** shader compiler | Mesa 25.0.7 + hakios's Metal (AIR) front end built on the Mac, patched for iOS 12's AIR. **Every CoreAnimation pipeline the phone actually asked for compiles for the A430**; 61 of 62 QuartzCore functions with all constants zero. |
| **G3** first draw | Mesa's own fd4 driver, cross-built for iOS 12, draws on the phone through our kernel: pixel exact. |
| **G4** what CoreAnimation needs | Texture sampling, varyings, constant buffers, premultiplied blending, BGRA8 targets at full panel size (2 073 600 of 2 073 600 pixels exact), CoreAnimation's real uber shader with its captured function constants. |
| **G4c** stray writes (fixed) | The uber shader at full panel size wrote outside its buffers. Root cause was dead private-memory stores past fd4's fixed 8 KB buffer; `tools/mesa-op2/ir3-fd4-pvtmem.patch` drops them. |
| **G4d/G4e** SMMU translation | Real SMMU translation for the A430 (boot-arg `gpu_xl`, off by default, 4 KB identity pages): stray GPU writes fault and are dropped instead of corrupting kernel memory. Full-size draws pixel-correct with zero faults. |
| **G5** Metal on the Adreno | `op2mtl` (Mesa fd4 behind a C API) plus the `OP2Metal` shim: with `metal=3` CoreAnimation composites the home screen, lock screen and dock blur on the GPU. Open: the OrangeTree game shows blank (SpriteKit pipelines return NULL). |
| **G5 again** (2026-11-29) | Rebuilt on the new Mac (Mesa against hakios-xnu-kernel `02a3784c`, our patches unchanged) and installed by the kernel at boot, since the phone's rootfs had neither file: backboardd and SpringBoard render through op2mtl (FD430), ~43 fps, shader cache on the phone. Open: `downsample_4`, `narrow_blur_23` and one uber variant are "not on the GPU". |

### Wi-Fi bring-up, step by step

The Wi-Fi/Bluetooth chip is a Qualcomm Atheros **QCA6174** (hw3.2) on PCIe root complex 1, not the SoC's WCNSS.
The kernel code is `iokit/Kernel/arm/OP2Wifi.cpp` (power, PCIe, chip registers) and `OP2Ath10k.cpp` (copy
engines, boot loader, firmware download, the firmware's HTC/WMI/HTT services, scanning, joining and WPA2, ported
from Linux's ath10k; the 4-way handshake follows wpa_supplicant). It is off by default; the boot-arg `wifi` in the `CMDLINE=`
line of `tools/build-daily.sh` sets how far it goes. **Each `wifi=N` runs every step of the lower numbers first, in
order, and stops at the first one that fails**: `wifi=10` runs the probe, steps 1 to 6 and then 7; `wifi=8` stops after
step 5. Every step has its own number (since 2026-11-25; before that steps 1 and 2a shared `wifi=2` and every later
step was one lower). Without the boot-arg (or `wifi=0`) nothing touches the Wi-Fi hardware. It runs in its own kernel thread 120 s
after boot, logs a verdict line (`RESULT:`) for each step it passes and the one it stops at, and repeats the last one
every 60 s so it survives in ramoops: `grep -a 'OP2 WIFI' op2-last-boot.log`.
Each change is checked first in a host simulation of the chip (and, for steps 5 and 6, of an access point):
[`tools/wifi-sim`](tools/wifi-sim/README.md) (38 scenarios); op2netd's page: `tools/op2netd-test/run.sh`.

| Step | `wifi=` (runs the rows above it too) | Result |
|---|---|---|
| off | 0 | The default (no `wifi` boot-arg): the Wi-Fi code does nothing. |
| probe | 1 | Read-only: logs the chip's pins, PMIC supplies, PCIe clocks and power domain. |
| **1** power + PCIe link | 2 | **Passes on the phone.** Chip power (bt_vreg, L30, bootstrap, WLAN_EN), the controller's supplies, clocks and TrustZone secure config, the 20 nm PHY and link training: the chip answers as `168c:003e`, class/rev `02800032`, link x1 Gen1. |
| **2a** chip registers | 3 | **Passes on the phone.** BAR0 (2 MB, on a 2 MB boundary at `0xf8a00000`), SoC wake, chip ID `00342aff` (rev 10 = hw3.2), readable about 80 ms after WLAN_EN; no reset needed. |
| **2b** DMA + boot loader | 4 | **Passes on the phone.** The copy engines (CE0/CE1 for boot-loader messages, CE7 as a window into the chip's memory), the target-side configuration and the first boot-loader (BMI) command, `GET_TARGET_INFO`: the chip answers version `05030000` (hw3.2) with no reset. |
| **2c** firmware boot | 5 | **Passes on the phone.** Board data (the phone's own `bdwlan30.bin`), the OTP calibration program and the firmware (`WLAN.RM.4.4.1-00309`, 681 KB in six segments through the diagnostic window), then `BMI_DONE`: 11 ms later the firmware sends its HTC ready message (2 send credits of 1792 bytes, 4 endpoints, HTC 2.1). Uses ath10k's `firmware-6.bin`, which stays out of this repository with the board data ([below](#wi-fi-firmware-files)). |
| **3** firmware services | 6 | The remaining copy engines (CE2-CE5), HTC connect of the firmware's data (HTT) and control (WMI) services, the WMI service-ready event (any host memory the firmware asks for), WMI init with ath10k's resource config, then the WMI ready event, which carries the chip's Wi-Fi MAC address; also the HTT version and a WMI echo. **Passes on the phone** (third run, progress rows 10-12): the copy-engine 5 override ath10k applies to QCA6174 was the missing piece. |
| **4** listen-only scan | 7 | **Passes on the phone**: about 5 networks and 20 beacons per 5.6 s scan since the receive fix of progress row 19 (the radio's reported noise floor, about -119 dBm on 2.4 GHz, is still lower than expected). Before it: ath10k's HTT rx ring, ath10k's start-up settings (chain mask for the board's one RF chain, ANI), the board's regulatory domain, a channel list with every channel passive (2.4 GHz 1-13, 5 GHz 36-165), a station interface with the chip's MAC. The log lists the networks heard (name, channel, signal, security) and each channel's noise floor and load. The chip does not transmit. |
| **5** join | 8 | **Passes on the phone** (progress rows 17 and 19). Finds the network named in `wifi-network.txt` ([below](#wi-fi-firmware-files)): in step 4's scan, else by asking for it by name (probe requests on 2.4 GHz channels 1-11, up to 4 rounds), else in one more listen-only scan. Checks it offers WPA2-PSK with AES (CCMP), starts the chip on its channel, creates the peer, then open authentication and association as a plain 802.11a/b/g station (frames go out through HTT: this firmware has no WMI management transmit). With `wifi=8` the run ends here: the phone leaves the network again (deauthentication, vdev down, peer delete, vdev stop). |
| **6** WPA2 | 9 | **Passes on the phone** (progress row 20): connected to an iPhone hotspot with WPA2, both keys confirmed by the firmware, the port open, 5 s connected without a deauthentication. Runs step 5 first, then the 4-way handshake (keys from the network name and password, message 3's MIC checked, the group key decrypted; message 4 is not waited for, as wpa_supplicant does), both keys into the chip, the port opened, 5 s connected counting data frames from the network, then it leaves as `wifi=8` does. The crypto (SHA-1, HMAC, the 802.11 PRF, AES key unwrap) is in the driver and checks itself against published test vectors first. |
| **7** data | 10 | **Passes on the phone** (progress row 21): DHCP lease from the hotspot in under a second, ping to it 3 of 3, 2-3 ms. After step 6, the first data through the keys: DHCP with the network (discover and request sent encrypted by the chip; the offer and ack are the first encrypted frames from the network, decrypted by the chip), then ARP for the router it names and 3 pings to it; ARP requests for our address are answered. The result line has the lease (address, router, DNS) and the ping times. Then it leaves as `wifi=8` does. Not yet a network interface for iOS. |
| **8** interface for iOS | 11 | **Passes on the phone: Safari loads google.com over Wi-Fi** (2026-11-26; also passes the simulation, scenarios 33 and 34). After step 7, `wl0`, a network interface for iOS (`bsd/dev/op2_wlan.c`, built like the USB link's `ue0`), gets the lease's address; the kernel publishes the lease in the sysctl `net.op2wlan`, and `op2shell` turns it into a configd service with Wi-Fi ahead of USB, so iOS takes its default route and DNS from the hotspot. Frames from iOS go out encrypted by the chip, up to 16 in flight; frames from the network go to iOS (which now answers ARP itself). The phone stays connected until the network ends it or the phone resets, with a status line (frames and bytes each way) every 60 s. Still polled, 802.11a/b/g rates, no power save. iOS learns about wl0 from op2netd, which the kernel puts on the phone and starts itself ([below](#testing-step-8-wi-fi-for-ios)). |
| **Manager** choose networks on the phone | 12 | **Passes on the phone** (progress row 23: joined a home router from the page, Safari over Wi-Fi, 8/21 Mbit/s; row 24: the page's settings); also the simulation (scenarios 35 to 37) and op2netd's page in a host test (`tools/op2netd-test/run.sh`). After step 4 the driver stays up and op2netd, which the kernel already starts, serves a Wi-Fi page at `http://127.0.0.1:8080` in Safari ([below](#choosing-a-network-on-the-phone-wifi12)): nearby networks, join with a password, disconnect, forget, Wi-Fi off. Steps 5 to 8 run again for each join. No rebuild for a new network; `wifi-network.txt` becomes optional (if present, that network is joined first). |

Next: why `op2wifid=2` (S2) froze its boot; then faster rates (HT), DHCP renewal, the range extender's DHCP (it
answered on the third discover once, 2026-11-27), power save, interrupts instead of polling.

#### Progress so far (2026-11-23 to 11-26)

The `wifi=` numbers below are the current ones; the runs themselves used the old numbering (one lower from step 2a on).

| # | What ran (commit) | What the log showed | What it told us |
|---|---|---|---|
| 1 | Read-only probe, `wifi=1` (`28c5cb3`) | Everything for Wi-Fi off: the PCIe controller's power domain collapsed, its clocks gated, its resets held | Under iOS nothing powers the chip, so the driver has to do the whole power-up. (The PMIC's L28/L30 registers read as zero from our side; the RPM still accepts requests for them.) |
| 2 | Step 1, `wifi=2` (`28c5cb3`) | **PASS** on the first run: `168c:003e`, class/rev `02800032`, link x1 Gen1; every RPM request acked, the TrustZone call returned 0 | The power sequence, clocks, PHY table and link training taken from Qualcomm's `cnss.c` and `pci-msm.c` work under XNU. |
| 3 | Step 2a (`5ef26ed`) | FAIL: the chip's SoC never woke (`rtc_state 00000000`) | BAR0 sat at `0xf8900000`, not aligned to its 2 MB size; the chip decoded it at `0xf8800000`, so every access landed 1 MB off. |
| 4 | BAR0 on a 2 MB boundary, checked by reading it back (`423f271`) | The SoC woke in 50 µs, but the chip ID and firmware indicator read `00000000` | Read too early: ath10k once had the same symptom (the ID reads 0 until the chip has initialised). |
| 5 | Poll for up to 5 s, cold reset only as a fallback (`9290d11`) | **PASS**: chip ID `00342aff` (hw3.2), valid 83 ms after WLAN_EN, no reset needed; the firmware indicator stayed 0 | Register access works, and ath10k's cold reset, its riskiest step, isn't needed. |
| 6 | Step 2b, `wifi=4` (`20094ef`) | **First DMA works**: the chip read its own memory through copy engine 7 into phone RAM (`pcie_state at 00401ee0`), no crash. PARTIAL: the boot ROM never reported "initialized" in 10 s, so BMI wasn't tried | After a plain power-on the ROM doesn't raise that flag. The chip's copy engines see their own memory at `0xf8a00000`, the BAR0 address; our DMA block (`39e8d000`) is well clear of it. |
| 7 | Try BMI without waiting; if it stays silent, reset only the chip's CPU and try again (`123f043`) | The chip's memory reads and writes all work, and the configuration read back correctly. But BMI got no answer, before or after the CPU reset: the chip never set up its side of the boot-loader channels (copy engine 0 has no receive ring, copy engine 1 no send ring) and never reported "initialized" | The boot ROM starts (it changes its reset-control register and has its tables in memory) but stops before announcing itself. Both reference drivers keep writing the chip's interrupt-enable register while they wait; we never did. |
| 8 | Wait the way ath10k does (interrupt enable rewritten every 10 ms, with the chip's interrupt-disable bit set so nothing reaches the phone); register dumps; cold reset only if BMI stays silent (`c13dd84`) | **PASS** (no reset): the ROM reported "initialized" 440 ms into the wait (1.1 s after WLAN_EN), and BMI answered version `05030000` (hw3.2), type 8 | Most likely the ROM waits for the host to enable its interrupt: without those writes it stayed silent for 10 s. No reset of any kind is needed. |
| 9 | Step 2c, `wifi=5`: firmware download and boot; all DMA memory now non-cacheable, so several receive buffers can be outstanding (`f05fb2a`) | **PASS** on the first run: board data to `00401fc0`, OTP executed (result 2), six firmware segments through the diagnostic window; the firmware's HTC ready came 11 ms after `BMI_DONE`: 2 credits of 1792 bytes, 4 endpoints, HTC 2.1 | The chip runs its real firmware. OTP result 2 is not an error: this firmware's feature flags tell ath10k to ignore the OTP result, and we do the same. 2 credits of 1792 bytes is also what ath10k logs for its other PCIe chips. |
| 10 | Step 3, `wifi=6`: HTC services, WMI init and ready, HTT version (`9bcbfb7`) | FAIL: both services connected (HTT endpoint 1, WMI endpoint 2), the WMI service-ready event came (TLV ABI matches; 1 RF chain, regdomain `0x6c`, no host memory wanted) and WMI init was delivered, but no WMI ready in 5 s; no crash | Everything up to WMI init works. Linux's ath10k and the phone's own Android driver (qcacld-2.0) both switch the chip onto its PLL clocks before downloading the firmware, set up for the board's crystal; we never did, so the firmware's radio side may have been running off the bare crystal. qcacld also runs the OTP once for the board ID first. |
| 11 | Step 3 again: the PLL switch both host drivers make, the OTP board-ID run, the firmware's debug log on, a longer wait with diagnostics (`ad6d248`) | FAIL, but the firmware's debug log held a crash register dump with a backtrace; one register pointed at entry 5 of the copy-engine table we wrote in 2b. PLL switch worked (48 MHz crystal) | ath10k overrides that entry for QCA6174 (`ath10k_pci_override_ce_config`): copy engine 5 is the firmware's own, and HTT messages go to pipe 1. Our port of 2b missed it. The crash also never raised the firmware's crash flag. |
| 12 | Step 3 with the CE5 override (target table entry 5, service map, no host ring on CE5; HTT on CE1) (`6cbea42`) | **PASS**: WMI ready 13 ms after init (status 0, the chip's MAC address, a Qualcomm one), HTT version 3.87, WMI echo answered, credits come back | The firmware is fully up and takes commands. The PLL switch stays: both host drivers make it. |
| 13 | Step 4, `wifi=7`: listen-only scan (`5064ce7`) | **FAIL**: the scan started, visited all 37 channels and completed in 5.6 s, but no beacon arrived (0 frames) | The radio tunes but the firmware delivers nothing: ath10k hands the firmware an HTT rx ring (with its aggregation config) before anything else, and the firmware's receive path needs it. |
| 14 | Step 4 with the HTT rx ring (127 buffers of 2 KB, ath10k's order: rx filter reset, ring, then regdomain and scan), per-channel radio reports (noise floor, busy and receive time) and beacons taken from the ring as well as from WMI (`bc129f5`) | **PASS, weak**: 2 networks (strongest -40 dBm), 3 beacons and 2 control frames in 5.6 s, all through the rx ring (none over WMI, no HTT rx indications); noise floor -107 to -118 dBm, air busy only around channel 11 | The receive path works now, but the radio hears only a strong nearby access point. The reported noise floor is below what a working receiver measures (about -95 to -105 dBm). ath10k also sets the chain mask to the board's one RF chain (we left the init's 7) and turns ANI on. |
| 15 | Step 4 with ath10k's start-up settings (PMF QoS, dynamic bandwidth, idle power save, tx/rx chain mask = 1, ARP access category, ANI on) (`742fb04`) | PASS: 5 networks instead of 2, the first beacon over WMI; noise floor unchanged (-106 to -119 dBm) | The chain mask was not what made the noise floor look low. Most of the frames the scans missed turned out to be the driver's fault (row 19): it read the receive buffers in ring order, and one buffer the chip never finished blocked all the others. |
| 16 | Steps 5 and 6, `wifi=9`: join an iPhone hotspot (WPA2) and run the 4-way handshake (`f80b533`) | **FAIL** at the first authentication frame: the hotspot was heard on the second scan (-42 dBm), the chip started on its channel and mapped the peer, the frame went out, but its completion came as HTT type 14 (MGMT_TX_COMPL_IND), which the driver did not read | For management frames sent through HTT this firmware reports completion with its own message (frame id, status 0 ok / 1 no ack / 2 dropped). Read now. |
| 17 | Step 5 reading MGMT_TX_COMPL_IND (`6191090`) | Run 1: **FAIL**, the hotspot not heard in 3 listen-only scans (4-5 networks each, 1-2 frames per network). Run 2, same image: **STEP 5 PASS**, the first association: hotspot heard on the second scan (-48 dBm), authentication and association requests acknowledged, AID 1. Step 6 **FAIL**: no message 1 within 10 s, although the firmware announced one 131-byte frame (the size of message 1) with an in-order rx indication | Transmit works both ways. Reception still misses most beacons. In rx full reorder mode the firmware names the buffers it filled (some offloaded: a short header instead of the rx descriptor); the driver only looked at buffers in ring order and never at that one. |
| 18 | Step 5 asks for the network by name: probe requests on 2.4 GHz channels 1-11 (12-13 stay listen-only), up to 4 quick rounds, then one more listen-only scan of every channel (`9b1c327`, run in row 19) | Not needed in that run: the hotspot was in step 4's scan | Stays for when the first scan misses the network. An access point answers a probe request with a probe response addressed to us and retries it until we acknowledge it: several chances instead of one. Checked in simulation (a hotspot that only answers probes, in the second round). |
| 19 | Steps 5 and 6 with in-order rx indications handled, probing by name (`9b1c327`) | Step 5 **PASS** (hotspot in the first scan, 4 beacons; 20 beacons in all now that a stuck buffer no longer blocks the rest). Step 6: message 1 read, message 2 acknowledged, **message 3's MIC checked** (the password and the key derivation are right), message 4 sent - the iPhone showed a connected device - but the firmware never confirmed message 4 and the driver gave up before installing the keys. Two WMI TX_PAUSE events came with message 3 | wpa_supplicant installs the keys right after sending message 4; so does the driver now. |
| 20 | Step 6 without waiting for message 4's confirmation (2 s at most), a repeated message 3 answered while connected, TX_PAUSE decoded (vdev pauses hold our sends as ath10k stops its queues; the others are only logged) (`45fc46f`) | **STEP 6 PASS**: hotspot in the first scan, joined in 48 ms, messages 1-3, message 4 sent (again never confirmed; an MCC tx pause stop/wake came with message 3), both keys installed and confirmed (also WMI install-key-complete events), port open, 5 s connected, no deauthentication, left cleanly. 0 data frames from the network in those 5 s | The phone is a WPA2 client of the hotspot. A hotspot sends a new client almost nothing until it asks for something (an address over DHCP), so the encrypted data path is not proven yet: that is the first thing for `wifi=10`. |
| 21 | Step 7, `wifi=10`: DHCP, ARP and ping through the keys; the OnePlus antenna-switch pins (GPIO 120, 121, 122, 124) logged with the other pins, read only (`9ebacc4`) | **STEP 7 PASS**: lease 172.20.10.6/28 (router and DNS 172.20.10.1, one day) 763 ms after the first discover; ARP reply from the router; ping 3 of 3, 2/2/3 ms. The antenna pins are outputs driven low, the state Android's driver sets at probe | The encrypted data path works both ways. The antenna switch is not what makes the noise floor look low. Next: a network interface for iOS and staying connected. |
| 22 | Step 8, `wifi=11`: `wl0` for iOS, staying connected (`191489d`); the kernel puts op2netd on the phone and starts it in place of `wifid`, since this phone has no op2shell (`b8d732a`) | **STEP 8 PASS**: `wl0` up with the lease; op2netd published it to configd; in the first minute 1,093 frames (977 KB) to iOS and 1,156 (121 KB) from iOS, 25 of them not acknowledged (retried), no drops, no beacon loss. **Safari loaded google.com over Wi-Fi.** (Earlier runs without a publisher: `wl0` up and connected for 19 minutes, but iOS sent only 4-8 frames and Safari said there was no connection.) A longer run: connected 1517 s (25 minutes), 9,985 frames (9.2 MB) to iOS and 10,433 (1.1 MB) from iOS, 1.3% retried, no drops or beacon loss: connected for the whole run, until the phone was powered off. |
| 23 | The Wi-Fi manager, `wifi=12` (`cde0ed2`, `6ac8cec`) | The build's network (the hotspot) not heard: skipped. From the page: the range extender joined (step 5 and 6 pass) but never answered DHCP, three times; the main router joined, DHCP lease in 1.6 s, `wl0` up; **Safari over Wi-Fi again, fast.com: 8 Mbit/s down, 21 Mbit/s up**; in the first 2 minutes 60,494 frames (80 MB) from iOS, 0.1% retried, 706 queue drops (iOS sends faster than 16 transmit slots), no beacon loss. | Choosing networks on the phone works with no rebuild. The rates are 11g only (54 Mbit/s on air), so the upload is near its ceiling; HT is the next speed step. The extender's DHCP silence is open (its EAPOL is version 1, the router's 2). An empty password field saved a WPA2 network as open (fixed: refused now). |
| 24 | The Wi-Fi page grows settings (`3d839ef`, `12c1c50`): a saved network joins on a tap, a "..." menu (Advanced, change password, forget), the connected network's details, per-network Advanced settings (join automatically, manual IPv4 with no DHCP, up to three DNS servers, search domains) | **Works on the phone** (the user's report; no log lines sent, and manual IPv4 and the DNS settings were not confirmed one by one). Host test 34 checks, simulation 38 scenarios. | Network settings can now be changed on the phone like a Linux connection profile. Next run (2026-11-27, `wifi=12 bt=2`, `666c8a0` + `5c3a7fe`): Wi-Fi again, this time with the range extender (DHCP offer after the third discover); `wifid` waits for an `IO80211Interface` (S0); Bluetooth's chip found running but silent after a reset; the kept log kept nothing (no zone headers found). |

#### Testing a step

1. Set `wifi=N` in the `CMDLINE=` line of `tools/build-daily.sh`, build, and boot as usual. From `wifi=8` up
   the network has to be in `firmware/qca6174/wifi-network.txt` (the build prints `[wifi-net] network ...`), and an
   iPhone hotspot's Personal Hotspot screen should stay open until the test is over.
2. Wait about 3 minutes after the UI comes up: the Wi-Fi thread starts 120 s after boot.
3. Shut down from Settings → General → Shut Down, then in TWRP:

```bash
adb pull /sys/fs/pstore/console-ramoops-0 ./op2-last-boot.log
grep -a 'OP2 WIFI' op2-last-boot.log | grep -v 'RESULT (repeat)'
```

The `RESULT:` line is the verdict; the lines before it show where a failing step stopped.

The console ring holds only the last 256 KB, and a frozen screen or GPU timeouts can flood it within a minute. The
important lines (every Wi-Fi line except the once-a-minute repeats, the Wi-Fi manager, op2netd, the kernel's helper
checks, what `wifid` asks for, Bluetooth) also go to a **kept log**: ramoops record zones that nothing else writes
under iOS (`bsd/dev/op2_keeplog.c`, each line with the time since boot). TWRP's ramoops (read on the phone
2026-11-27) is 1 MB at `0xac000000`: 190 record zones of 4 KB, then the 256 KB console, then 4 KB each of ftrace and
pmsg. The kernel writes the zone headers itself (the first version looked for TWRP's and found none, so nothing was
kept) and fills zones 0 to 63 in order (256 KB; the last one keeps the newest lines once they are all full). In
TWRP they show as `dmesg-ramoops-0`, `-1`, ...; to get them in order:

```bash
adb shell 'cd /sys/fs/pstore && i=0; while [ -f dmesg-ramoops-$i ]; do cat dmesg-ramoops-$i; i=$((i+1)); done' > op2-kept.log
```

The console ring itself is kept quieter by boot-arg `op2quiet` (on by default, no need to set it; `op2quiet=0` shows everything): in a 2026-11-26 log 61% of the ring was NECP delegation refusals (mostly `dasd`), 8% code-signing page notes and about 17% three lines per crash. Quiet, the first two are not logged at all, and a crash is one line (`PROC_EXIT_CRASH (sig N): pid, name, registers`; 3 per process name instead of 24). FB, Wi-Fi, thermal, touch (`OP2I2C`), AKS and the other `OP2` lines are unchanged.

It holds this boot's lines only (emptied at the first line of each boot). The console says where it went, early in the
boot: `OP2 KEEP: important lines also go to ramoops record zones 0-63 at ac000000 ...`. Boot-arg `op2keep=0` turns it
off.

#### Testing step 8 (Wi-Fi for iOS)

`wifi=11` stays connected, so there is no final `RESULT:` line while it runs: look for `STEP 8 PASS: wl0 up with ...`
and the `wl0 up N s:` status lines that follow every 60 s (the counts grow while iOS uses the connection). The phone
stays on Wi-Fi until the boot's `op2_deadline` (2 h with `tools/build-daily.sh`) or until you shut it down.

1. Nothing to install by hand. iOS only uses wl0 once something tells configd (iOS's network configuration daemon)
   that wl0 is the network, with its router and DNS. That is **op2netd** (`userland/op2netd`, ~105 KB), which
   `tools/build-xnu.sh` compiles with the Xcode SDK and builds into the kernel (`[op2netd] embedding op2netd: N bytes`).
   At every boot, before launchd starts, the kernel writes it to `/usr/sbin/op2netd` when it differs
   (`bsd/kern/op2_shell_sync.c`), and when launchd starts Apple's Wi-Fi daemon `/usr/sbin/wifid` (it has no Apple
   Wi-Fi hardware to drive here) the kernel runs op2netd instead: op2netd starts its publisher, then turns itself into
   the real wifid, so wifid's launchd job carries on. Only while booted with this kernel; boot-arg `op2netd=0` turns
   it off. The publisher reads `net.op2wlan` every 3 s and publishes wl0 ahead of USB (`op2netd: wl0 published as
   primary network`). op2shell (USB shell + SSH) does the same if it is on the phone; the kernel keeps that copy
   current too when it carries one (`[op2shell] embedding ...`, which needs the dash, toybox and dropbear builds).
   The boot-time lines are soon pushed out of the 256 KB ramoops ring, so step 8 repeats them as
   `OP2 WIFI: 8: op2shell: ... | op2netd: ...; wifid starts redirected N time(s), op2netd running`.
   Without either publisher wl0 is up and connected, but Safari says the iPhone is not connected to the Internet,
   and the `wl0 up` lines show almost no frames from iOS.
2. Set `wifi=11`, keep the hotspot's Personal Hotspot screen open, build, boot, and wait about 3 minutes.
3. The console (USB serial log) shows `op2netd: wl0 published as primary network (...)` a few seconds after
   `STEP 8 PASS`. Over SSH or the USB shell, `/usr/local/bin/op2net example.com` fetches a page; then try Safari. To be sure it is Wi-Fi and not USB, unplug the cable (or stop the Mac's NAT) and
   watch the hotspot's connected-device count; the status lines in the log afterwards show the traffic.

#### Choosing a network on the phone (`wifi=12`)

1. Boot with `wifi=12` (for example `EXTRA="wifi=12" bash tools/build-daily.sh`). About 2 minutes after boot the
   driver has scanned. `wifi-network.txt` is optional: if it names a network and that network was heard in the scan,
   it is joined first; if not, it is skipped for this boot at once (no probing, and the kernel never tries it again;
   join it once on the page to have op2netd remember it).
2. In Safari open **`http://127.0.0.1:8080`**. The page is served by op2netd on the phone itself, so it opens even with
   no network. Share, then Add to Home Screen, gives it an icon.
3. Tap a network, type its password, then Join. A saved network (or an open one) joins at once when tapped; its
   "..." menu has "Change password..." and "Forget this network". The page refreshes every 5 s (not while a menu is
   open): "Joining...", then a check mark with the address, or "Could not join" with the driver's reason (a wrong
   password shows as the 4-way handshake timing out). An empty password for a WPA2 network is refused, never saved.
   Tap the connected network at the top for its details: address, subnet mask, router, DNS, security, channel,
   signal and access point (from the last scan), the phone's Wi-Fi address, data received and sent, time connected.
4. Joined networks are saved on the phone (`/var/root/Library/op2netd/networks`: the name and the key derived from the
   password, never the password itself; root only). After a boot, or when the network goes away and comes back, op2netd
   joins the strongest saved network it hears. "Disconnect" pauses that until you pick a network; "Forget" removes one
   (saved networks not heard now are listed under "Saved, not in range"); "Turn Wi-Fi off" stops the driver until the
   next boot.
5. **Advanced** (a saved network's "..." menu, the connected network's details, or a network under "Saved, not in
   range"): per-network settings, kept with the saved network, like a Linux connection profile:
   - **Join automatically** on or off.
   - **IPv4**: Automatic (DHCP) or Manual (address, subnet mask, router). Manual skips DHCP: op2netd's join command
     carries the address (`join ... static <address> <netmask> <router> <dns>`) and step 7 uses it as it is, then ARPs
     and pings the router as usual. Changing it while connected joins again.
   - **DNS**: up to three servers in order, "Also use the network's DNS" (after yours), search domains. They go to iOS
     (configd's `ServerAddresses` and `SearchDomains`) within 3 s, without reconnecting. With no servers set: the
     network's own, then 1.1.1.1, as before.
   Bad values are refused with the reason, and the form comes back as typed.
6. "Scan again" while connected stalls traffic for a few seconds (the radio visits every channel).

In the log: `OP2 WIFI: mgr: manager: <state>` for every change (`idle`, `scanning`, `joining <name in hex>`, `connected
<name> <address>`, `failed <name> <why>`, `off`), and the usual step 5 to 8 lines for each join. Underneath, op2netd and
the driver talk through three sysctls (`bsd/dev/op2_wlan.c`): `net.op2wlan_cmd` (`scan`, `join <name in hex> <key in hex
| -> [static <address> <netmask> <router> <dns>, 8 hex digits each]`, `leave`, `off`; root only), `net.op2wlan_scan` and `net.op2wlan_state`.

#### Wi-Fi firmware files

Step 2c and later (`wifi=5` and up) need two files in `firmware/qca6174/` of the checkout you build from. That folder is in
`.gitignore`: the firmware is Qualcomm's and is not redistributed here.

* `firmware-6.bin`: ath10k's firmware for this chip, from linux-firmware (`ath10k/QCA6174/hw3.0/firmware-6.bin`,
  version `WLAN.RM.4.4.1`). Most Linux PCs already have it in `/lib/firmware/ath10k/QCA6174/hw3.0/`; if it is
  compressed there, unpack it: `zstd -d firmware-6.bin.zst -o firmware-6.bin` or `xz -dk firmware-6.bin.xz`.
* `bdwlan30.bin`: the phone's own board data (its calibration), 8124 bytes, from the phone's Android firmware.

`tools/build-xnu.sh` runs `tools/gen-wifi-fw.py`, which embeds both in the kernel and prints
`[wifi-fw] embedding firmware WLAN.RM.4.4.1-...`. Without them the kernel still builds, and step 2c reports that no
firmware is built in.

Steps 5 and later (`wifi=8` and up) join a network you name in a third file in the same folder,
`firmware/qca6174/wifi-network.txt`: the network's name on the first line, exactly as it appears (upper and lower
case, spaces and apostrophes count), and its password on the second (leave the second line out for an open network):

```
iPhone
your-password
```

The build prints `[wifi-net] network iPhone (WPA2-PSK) ...`. The password is not built in: `gen-wifi-fw.py` turns it into
the WPA2 key (as `wpa_passphrase` does) and the kernel only gets that key, in a header that is also gitignored. Anyone
with the boot image can still join that network, so don't share images built with it. For an iPhone hotspot, keep
**Maximize Compatibility** on (2.4 GHz, WPA2) and the Personal Hotspot screen open while the phone boots.

#### The status-bar Wi-Fi icon (what `wifid` asks for)

SpringBoard's Wi-Fi icon and Settings' Wi-Fi switch come from Apple's `wifid`, which finds no Apple Wi-Fi driver here.
The plan is to have the kernel answer it as that driver would (never patching SpringBoard), one request at a time.
Every boot records what `wifid` asks the kernel for, as `IOK wifid:` and `OP2 WIFID:` lines on the console and in the
kept log: the IOKit classes and paths it looks up or waits for, what it opens, the registry properties it reads
(each once), and each distinct ioctl (the interface name, Apple80211's request words, the answer). Boot-arg
`op2wifid=0` turns it off.

- **S0** (2026-11-27): `wifid` opens AppleKeyStore and the power root domain, reads the battery's properties, looks
  for `IODeviceTree:/product` (not there), and **waits for an `IO80211Interface` to be published**. Its only network
  ioctl is `SIOCGIFMEDIA` (an interface's medium; `lo0` answers "not supported"): how it would recognize a Wi-Fi
  interface, so `wl0` will have to report an 802.11 medium.
- **S1** (`op2wifid=2`, 2026-11-27): when the Wi-Fi manager comes up, the kernel publishes a stand-in
  `IO80211Interface` (`iokit/Kernel/arm/OP2Wifid.cpp`: BSD name `wl0`, the chip's MAC). On the phone `wifid` read its
  `BSD Name` at once and then did nothing more: `wl0` itself only appeared at step 8, after the first join.
- **S2** (`op2wifid=2`, run 2026-11-28; that boot froze with Apple's wifid at 99% CPU from 23 s on, before the stand-in existed at 136 s, so the cause is open; `op2wifid=1` boots normally): `wl0` is created (down, no address) just before the stand-in is published, as a
  Wi-Fi interface (XNU's `IFNET_SUBFAMILY_WIFI`, functional type "Wi-Fi infrastructure") that answers `SIOCGIFMEDIA`
  with 802.11 (active while connected). The trace also logs `wifid`'s sysctls (interface lists and indexes go
  through them). Without the boot-arg, `wl0` is as before.

### Bluetooth bring-up

The QCA6174's Bluetooth side is not on PCIe: it talks HCI over a UART, BLSP2 UART2 at `0xf995e000` (Linux's
`ttyHS0`), pins 45-48 (TX, RX, CTS, RFR, function 2); reset = PM8994 GPIO 19 (low = in reset); supplies as Wi-Fi
(`bt_vreg`, S4, L30). Boot-arg `bt=N`, run first in the Wi-Fi thread (120 s after boot), lines `OP2 BT:`, also in the
kept log; works with or without `wifi=`.

| Step | `bt=` | What it does | State |
|---|---|---|---|
| probe | 1 | Reads the pins, the reset line, the supplies and the UART's clocks (its registers only if those run) | not run yet |
| **1** out of reset | 2 | Supplies on; RX and CTS as plain inputs (pulled down / up); 200 ms watching the lines as found; reset low 50 ms, then high, 5 s watching for the chip's TX going high (idle) and its RTS going low (ready); back in reset | **FAIL so far.** First run (2026-11-27): the chip was found running (reset line already high, RX at 1 against a pull-down: its TX idling, so pin 46 is its TX; probably left on by an earlier Android boot), but after a reset nothing for 1 s. Two more runs started it cold (reset low, `bt_vreg` off): nothing in 5 s, nor in 5 s after Wi-Fi raised WLAN_EN. That retry, done inside Wi-Fi's power-up, broke Wi-Fi's PCIe link training for that boot, so it is removed. The device tree asks for nothing more than these supplies and the reset line. |
| **2** talk to it | 3 | The UART clocked (BLSP2 AHB vote; UART2 clock 7.3728 MHz = GPLL0 × 192/15625), pins 45-48 on function 2, UART_DM v1.4 at 115200 8N1, polled, our RFR asserted. Chip held in reset while that is set up, then released: 500 ms of whatever it sends by itself, then Qualcomm's "get version" (`01 00 fc 01 19`, what Linux's `hci_qca` sends first) and HCI Reset (`01 03 0c 00`; the answer is `04 0e 04 01 03 0c 00`), all logged in hex. Back in reset. Runs instead of step 1. | **fails** (2026-11-28: UART up at 7.3728 MHz, no byte from the chip by itself or to either command, CTS 1; next: the 32 kHz sleep clock) |

Next: if step 2 gets no answer, the 32 kHz sleep clock (Linux's `hci_qca` needs it for the QCA6174); then the
leads from HakiOS's `Documentation/bluetooth.md` (a WCN6750, so not a direct match): try the UART in several
configurations until HCI Reset is answered, power the RF reference clock, check the chip's ready pin. If it answers, Qualcomm's patch and
configuration download (step 3), then scanning; the phone's own page (op2netd) for pairing, as for Wi-Fi.

### Clock (RTC)

Today the kernel's clock starts every boot at a fixed date (`sGMTBaseSec` in OP2PlatformExpert.cpp) plus uptime,
and is only right once iOS sets it over the network. The phone does have a clock that keeps counting while the
battery is connected: the PM8994's RTC (SPMI slave 0, `0x6000`; the phone's device tree: `qcom,qpnp-rtc`,
`qcom,qpnp-rtc-write = <0>`). Writing it is locked, and Android's boot log shows it at 3520 s (it counts from when
the power chip came up, not from 1970), so like Android we will keep an offset: real time = RTC + offset, the offset
saved when the network time is known.

| Step | What it does | State |
|---|---|---|
| **1** read it | OP2Battery reads the RTC (control `+0x46`, bit 7 = running; seconds `+0x48`, 4 bytes, read again if a carry tore them, as Linux's `qpnp-rtc`) at start and in its next two 30 s polls; `OP2 RTC:` lines, also in the kept log. Nothing is set. Boot-arg `op2rtc=0` off | **passes** (2026-11-28 23:16: running, raw 187893 s, both checks "counting 1 s/s"; RTC + the saved offset gave the boot time to within seconds) |
| 2 use it | HakiOS's design (their commit `6d5139e9`): the RTC stays read-only; once the network time is known, op2netd saves the offset in `/private/var/db`; at a boot without network, the kernel reads it before launchd and sets the clock to RTC + offset, never backwards and never more than 10 years past the build. With no offset saved, the clock starts at the kernel's build time, raised to the newest time the volumes know (their `5cfba6b0`) | next |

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
* `tools/rootfs-journal.sh` rebuilds the journaled rootfs from the clean image, installs the GPU driver, OP2Metal,
  games and the USB shell/SSH launcher with its launchd job, and streams it to userdata
  (needs `sudo` on the Mac for file ownership inside the image). It **erases the phone's iOS userdata** and needs the
  iOS images in `out/` (`ios12-userdata-fixA.dmg`, `038-87140-050.dmg`), which were lost on 2026-11-28. Not needed
  for the GPU userland or op2netd: the kernel installs those itself at boot.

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
  [kernel changes](docs/OP2_KERNEL_CHANGES.md), [hacks](docs/HACKS.md), history.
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
* **Qualcomm's KGSL** (GPL, in the OnePlus kernel source) — read as the reference for the A430 bring-up sequence.
* **Linux ath10k** (ISC) — the copy-engine, diagnostic-window and BMI code in `OP2Ath10k.cpp` is ported from
  `drivers/net/wireless/ath/ath10k`; the Atheros/Qualcomm copyright lines and the ISC permission notice are kept in
  that file. The PCIe and Wi-Fi power sequences were read from Qualcomm's `pci-msm.c` and `cnss.c` (GPL, OnePlus
  kernel source).
* **[dipa-studio/ios-sweet](https://github.com/dipa-studio/ios-sweet)** — the method this port started from.
