# Bluetooth and the clock (RTC) on the OnePlus 2 (iOS 12 port)

Moved here from the README (2026-12-05). Wi-Fi, which shares the QCA6174 chip and the kept log used here, is in
[WIFI.md](WIFI.md).

## Bluetooth bring-up

The QCA6174's Bluetooth side is not on PCIe: it talks HCI over a UART, BLSP2 UART2 at `0xf995e000` (Linux's
`ttyHS0`), pins 45-48 (TX, RX, CTS, RFR, function 2); reset = PM8994 GPIO 19 (low = in reset); supplies as Wi-Fi
(`bt_vreg`, S4, L30). Boot-arg `bt=N`, run first in the Wi-Fi thread (120 s after boot), lines `OP2 BT:`, also in the
[kept log](WIFI.md#testing-a-step); works with or without `wifi=`.

| Step | `bt=` | What it does | State |
|---|---|---|---|
| probe | 1 | Reads the pins, the reset line, the supplies and the UART's clocks (its registers only if those run) | not run yet |
| **1** out of reset | 2 | Supplies on; RX and CTS as plain inputs (pulled down / up); 200 ms watching the lines as found; reset low 50 ms, then high, 5 s watching for the chip's TX going high (idle) and its RTS going low (ready); back in reset | **FAIL so far.** First run (2026-11-27): the chip was found running (reset line already high, RX at 1 against a pull-down: its TX idling, so pin 46 is its TX; probably left on by an earlier Android boot), but after a reset nothing for 1 s. Two more runs started it cold (reset low, `bt_vreg` off): nothing in 5 s, nor in 5 s after Wi-Fi raised WLAN_EN. That retry, done inside Wi-Fi's power-up, broke Wi-Fi's PCIe link training for that boot, so it is removed. The device tree asks for nothing more than these supplies and the reset line. |
| **2** talk to it | 3 | The UART clocked (BLSP2 AHB vote; UART2 clock 7.3728 MHz = GPLL0 × 192/15625), pins 45-48 on function 2, UART_DM v1.4 at 115200 8N1, polled, our RFR asserted. Chip held in reset while that is set up, then released: 500 ms of whatever it sends by itself, then Qualcomm's "get version" (`01 00 fc 01 19`, what Linux's `hci_qca` sends first) and HCI Reset (`01 03 0c 00`; the answer is `04 0e 04 01 03 0c 00`), all logged in hex. Back in reset. Runs instead of step 1. | **fails** (2026-11-28: UART up at 7.3728 MHz, no byte from the chip by itself or to either command, CTS 1; next: the 32 kHz sleep clock) |

Next: if step 2 gets no answer, the 32 kHz sleep clock (Linux's `hci_qca` needs it for the QCA6174); then the
leads from HakiOS's `Documentation/bluetooth.md` (a WCN6750, so not a direct match): try the UART in several
configurations until HCI Reset is answered, power the RF reference clock, check the chip's ready pin. If it answers, Qualcomm's patch and
configuration download (step 3), then scanning; the phone's own page (op2netd) for pairing, as for Wi-Fi.

## Clock (RTC)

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
