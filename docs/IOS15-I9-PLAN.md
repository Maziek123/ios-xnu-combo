# I9 display on iOS 15: step plan (2026-12-02)

Goal of this part of I9: SpringBoard gets a main display and iOS 15's UI appears on the panel, drawn by
CoreAnimation's **software renderer** (no GPU). Touch, buttons and 4 CPUs follow as their own steps.

## Starting point (what the logs and binaries show)

- SpringBoard aborts: `NSInternalInconsistencyException 'we expect a mainDisplayConfiguration - CADisplayClass:
  CADisplay, mainDisplay: (null)'` (logs/daily-20261202-215722.log). The iOS 15 kernel has no display service.
- iOS 15.6 QuartzCore still has the software renderer ("image is too large for software renderer"), so the
  CPU path main used first on iOS 12 is possible.
- IOMobileFramebuffer.framework (iOS 15) still matches `IOMobileFramebuffer` services and counts `/arm-io`
  children with device_type `display-subsystem` (reads canvas-width/height). tools/mkadt.py already has
  `/arm-io/disp0` (display-subsystem, 1080 x 1920).
- But its calls now go through a function table (most exported functions are stubs that return an error), so
  the **user-client selector numbers and structures may differ** from main's iOS 12 list
  (OP2Framebuffer.cpp header: 3 GetLayerDefaultSurface, 4 SwapBegin, 5 SwapEnd 0x46c, 6 SwapWait, ...).
  Same risk for IOSurface (main's OP2Surface.cpp implements iOS 12's IOSurfaceRootUserClient).
- main's display code (OP2Framebuffer.cpp 2611 lines, OP2Surface.cpp 1450, OP2Digitizer.cpp 1453) is tied to
  its GPU driver, CPU governor/boost, respring, kept log and touch. Those parts are not copied in the first steps.

## Steps (one commit each, after the user's yes; each checked with a 2-minute boot)

| Step | What | Check (log) |
|---|---|---|
| D1 | IOSurface: main's OP2Surface.cpp (IOCoreSurfaceRoot + IOSurfaceRootUserClient) as is, plus a log of every selector with input/output sizes (capped) | which selectors iOS 15's backboardd / SpringBoard call; surfaces created without errors, or the first mismatch named |
| D2 | Display service, minimal: AppleCLCD / IOMobileFramebuffer from main **without** GPU, governor, boost, respring, touch hooks; the continuous-splash framebuffer (1080x1920 BGRA, 0x03401000) and MDP kick kept as on main; user client logs every selector + sizes | SpringBoard no longer aborts on `mainDisplay: (null)`; the list of IOMFB selectors iOS 15 uses |
| D3 | Map iOS 15's selectors/structures (IOMobileFramebuffer function table + the D1/D2 logs) and make GetLayerDefaultSurface / SwapBegin / SwapEnd / SwapWait work; CPU copy of the surface to the panel | camera picture (Iriun, telephoto 2x) of the panel showing iOS 15 drawing |
| D4 | Fix the IOSurface layout differences D3 runs into, one at a time | the lock screen draws completely |
| D5 | Touch + Home (OP2Digitizer, OP2I2C from main) | a REAL touch moves the UI (no synthetic input) |
| D6 | SMP: 4 CPUs (PSCI CPU_ON), then the CPU governor; **cap below 800 MHz above 70 C** (user rule) | cpus=4 stable for the test boot |

## Rules for these steps

- Boot deadline stays 2 minutes; longer only when a step shows progress that needs it (user, 2026-12-02).
- Panel writes only through the existing continuous-splash memory and MDP registers main uses; no new
  display-hardware values (keep driver behaviour and hardware values as on iOS 12).
- No CPU voltage changes; boost/governor code is not part of D1-D5.
- Back up every kernel file before editing (kernel-backup/ios15-i9-*/pre/).

## D3 findings (2026-12-04, from logs/daily-20261204-170447.log + IOMobileFramebuffer.framework disassembly)

- iOS 15 SwapEnd (selector 5) struct is 792 bytes (0x318). IOMobileFramebuffer keeps it at fb+24; SwapBegin
  (selector 4) memsets it and stores the swap id at fb+104 = **rec+0x50** (our code reads rec+0x40: always 0, so
  SwapWait / fCompletedSwapID never track real ids). kern_SwapSetLayer: surface id of layer n at rec+0x54+4n,
  enable mask rec+0x104, "layer cleared" mask rec+0x108 (our iOS 12 fallbacks 0x54 / 0x104 already match).
- Selector 52 = IOMobileFramebufferSwapCancel(token) (function table slot 1504). After minute 4 backboardd loops
  SwapBegin -> SwapCancel -> IOSurface sel 2/3 x2, with no SwapEnd: presents stop at 73 while backboardd uses
  ~63 % of the CPU.
- IOSurface sel 2 replies: iOS 15 asks for 3936 (0xf60) bytes, we fill 2664 (0xa68, the iOS 12 lock result).
  sel 27 (136 bytes in) returns unsupported (0xe00002c7), 10 times.
- IOMFB has a FrameInfo notification handler (needs >= 2 args: a field mask, then values; field names from a
  table, e.g. "Issued_time") - candidate for the swap-completion signal iOS 15's CoreAnimation waits on.
  Our kernel only sends the type-5 vsync notification (as on iOS 12).
- Next: read QuartzCore's IOMFB swap path for why it cancels (in-flight limit / completion), then fix the swap
  id offset + completion signal in OP2Framebuffer.cpp.

### D3 results (2026-12-04, afternoon/evening; all uncommitted, backups in kernel-backup/ios15-swapid, ios15-scaler)

Root cause of the SwapBegin/SwapCancel loop (call stacks logged from the kernel, op2_psnap_ustack): CoreAnimation renders
each frame (SWContext, software renderer), then IOMFBDisplay::finish_update copies it into the display page with
IOMFBDisplay::copy_surface -> CA::WindowServer::IOSurface::copy_iosurface -> IOSurfaceAcceleratorTransformSurface.
The iOS 15 kernel had no AppleM2ScalerCSCDriver (main's OP2Scaler.cpp was not ported), the copy failed, the page's
"ready" bit stayed clear and the swap was cancelled: ~3000 wasted renders a minute.

Fixes, one 5-minute run each (logs/daily-20261204-18*.log, 19*.log):
| Change | Frames to panel / min | backboardd CPU | kernel CPU |
|---|---|---|---|
| before (no scaler) | ~8 (3000 cancelled) | 58 % | - |
| OP2Scaler.cpp ported, transform = CPU copy (sel 1, 360-byte struct: +0 src id, +4 dst id) | ~190 | 84 % | 4 % |
| op2dispsize=1: GetDisplaySize / frame info report the panel 1080x1920 (iOS 15 CA renders at that size; no scaling) | ~2000 | 22 % | 62 % (page copy) |
| carveout slots 8 MiB (OP2Surface.h): both pages direct scanout | ~2000 | 27 % | 54 % (pixel sampling) |
| fClientUI off by default, sparse early-exit "anything drawn" sampler, half-black check every 30th | ~3300 (57 fps) | 59 % | 4 % (present 0.4 ms) |
| op2vsync_us=100000 (10 Hz) | 600 | 12 % | low; installd/lsd finally get CPU |
Also: swap id read at rec+0x50 (iOS 15), vsync notification carries the interval (CA: next vsync = ts + interval),
SwapBegin/SwapEnd/SwapCancel/IOSurface-create/scaler counters on the per-minute "OP2 FB TL" line.

### After D3 (2026-12-04 evening)
- 30-minute run at 10 Hz (logs/daily-20261204-193404.log): the **data migration finished**; at ~17 min SpringBoard
  started Setup Assistant (Setup, WallpaperMigrator, splashboardd running; 220 IOSurfaces created); frames until ~20 min.
- The result persists: the next boots run no migration; Setup starts within ~2 min.
- op2noexec=mediaserverd blocks SpringBoard's main thread in CoreMedia/MediaExperience (launchd holds the lookup);
  op2noexec=CommCenter blocks it in CoreTelephony. With neither refused (logs/daily-20261204-195308.log) SpringBoard
  and Setup draw from minute 2-3: ~360 frames/min at op2vsync_us=100000, backboardd ~68 % CPU.
- Boot args for the current best boot: op2dispsize=1 op2vsync_us=100000 (no op2noexec).
- Next: see what is on the panel (camera), get past Setup Assistant to the lock screen (purplebuddy SetupDone etc. on
  userdata: needs the user's OK), cut backboardd's compositing cost, mediaserverd's crash loop (audio), logd CPU.
