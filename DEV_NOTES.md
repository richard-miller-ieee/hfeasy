# Bring-up notes — 2026-12-06

These notes record the UART experiments and build details for continuing the
Wi-Fi-to-serial passthrough work.

## Repository and build

- HFeasy is LPB130/LPx30 firmware. The application modules are in `src/`;
  the WSL build uses SDK 4.13 and the root `Makefile`.
- Build from the repository root in Ubuntu WSL:

  ```sh
  cd /mnt/c/code/HFEASY/hfeasy
  touch src/config.c
  make
  ```

- `BUILD_TIMESTAMP` is defined in `src/config.c` from `__DATE__` and `__TIME__`.
  Rebuild `config.c` to refresh it; `touch src/config.c` forces that on an
  incremental build.
- The timestamp is shared by the web footer and startup log. The shared web
  layout is used on the pages linked from the main page.
- Use `projects/build_lpxx30/HFEASY_UPGRADE.bin` for the web updater.
- A full WSL rebuild with `make -B` completed after the recent hardware-feature
  cleanup and generated both firmware images. The build still reports existing
  warnings in GPIO, MQTT, HTTP, and timer code.
- Before rebuilding, keep a non-overwriting backup of the current
  `projects/build_lpxx30/HFEASY_UPGRADE.bin`. The image before the latest
  build is backed up as
  `projects/build_lpxx30/HFEASY_UPGRADE.pre-uart-passthrough-stage4.bin`.
- The latest incremental WSL build succeeded with the UART heartbeat controls.

## Hardware cleanup

- Buzzer support was removed and committed as `593ad42`.
- Dimmer and software-I²C support, plus standalone LED support, were removed
  and committed as `8c269aa`. The three Keil project files were also deleted
  and remain deleted.
- The relay control remains. Its hardware indicator is part of the relay, not
  a standalone LED. Legacy config, GPIO, and timer slots remain reserved to
  avoid shifting stored IDs/layout.
- The post-cleanup LPB130 build succeeded. The rebuilt application archive
  contains no standalone LED, dimmer, or software-I²C objects or symbols.
- Removed unused commented-out log and HTTP dispatch code and the `/hf`
  redirect registration. The HTTP page table reserves a terminating slot
  for its registered callbacks.
- After initialization, the relay pin cycles off/on 20 times, with 100 ms per
  state, and ends physically on. This operates the connected load. Direct pin
  changes do not update or publish relay state, which may remain out of sync.
  Other relay commands are allowed during the sequence and may be overridden.

## Potential LPB130-only source cleanup

- Supporting only the current LPB130/LPx30 device could remove roughly a
  couple hundred lines of legacy LPB100/LPT100 conditional source, mainly
  platform GPIO mappings and device configuration/UI branches in `src/gpio.c`
  and `src/config.c`, plus small LPXX00 time adjustments in `src/timer.c`.
- `src/httpd.c` has no device-specific conditional code; its `#if 1` is
  unconditional.
- This would primarily simplify the source, not shrink the firmware: the
  LPB130 build already excludes the `__LPXX00__` branches at preprocessing
  time. Revisit config and reserved-slot compatibility before removing legacy
  definitions.

## Development network setup

- The device is configured as a Wi-Fi client connecting to `abuklea`, with a
  static IP address of `192.168.0.120`. This is intended to streamline the
  development and firmware upload cycle.
- Use this address to reach the device on the development network. Ensure the
  address is available and the development computer is on the same network.

## UART findings

- The SDK documents `hfuart_open(0)` as the data UART and
  `hfuart_open(1)` as the debug UART (`sdk/4.13/include/hsf/hfuart.h`).
- LPB130 pin comments in `src/gpio.c`: UART1 RX is module pin 19 and UART1 TX
  is pin 21; UART0 TX is pin 25 and UART0 RX is pin 27.
- The SDK's `PeripheralNames.h` selects UART0 for stdio by default; it selects
  UART1 only with `RDA5991H_RF_TEST_APP`. The current WSL build flags do not
  define that macro. `printf()` therefore was not a dependable way to target
  UART1 in this build.
- The module's boot ROM emits its banner at 921600 baud. An application message
  sent at 115200 appeared as garbled characters when the monitor stayed at
  921600. Switching the monitor to 115200 displayed the application message.
- A direct `hfuart_open(1)` + `hfuart_config(..., 921600, ...)` +
  `hfuart_send()` test produced a readable application line at 921600:

  ```text
  Booting - build Dec  4 2026 17:34:06
  ```

- The standalone UART boot message was subsequently removed; the periodic
  heartbeat is now the UART startup/health indication.
- nReload was not jumpered during the cold-boot test. The user reports that
  holding the dongle button resets the running code.

## Current UART experiment

- `src/uart.c` provides `uart_init()`, which opens/configures UART1 (debug) at
  921600 8N1 and UART0 (CN1/data) at 9600 8N1. UART open/configuration failures
  are logged. After either port is configured, it starts a low-priority thread
  that sends a distinct CRLF-terminated heartbeat on each configured UART
  immediately and then every five seconds. The UART0 heartbeat is diagnostic
  traffic and must be removed before connecting a live Modbus RTU device.
- The main page can enable or disable both UART heartbeats. The setting is
  enabled on startup and is not saved across resets; changes take effect at
  the next heartbeat check, although a send already in progress may finish.
- Passthrough experiment stages 1 (idle thread) and 2 (UART1 echo) passed
  hardware testing. Stage 3 tested raw UART0 echo. Initial testing showed the UART0
  heartbeat but no echo; the FTDI loopback passed and the user confirmed the
  UART0 RX wiring had worked previously. At 9600 8N1, individual characters
  echo correctly, but a burst is garbled and 500 ms spacing was not reliable.
  At 200 ms spacing, the logged bytes matched the
  input but the echo was garbled; UART0 heartbeat and web sends were clean.
  A temporary 20 ms delay before each byte improved echo at 20 ms spacing and
  slower, but 10 ms spacing still garbled. The dongle has discrete RS485
  direction sensing. Buffering until a 20 ms idle gap echoed typed text but
  pasted text remained partly garbled. Real binary RTU traffic was not
  verified; the user chose to proceed to UART1-to-UART0 forwarding.
- Stage 4 forwards raw UART1 input to UART0, without a return path or Modbus
  processing; the user reports that one-way forwarding works in hardware.
  UART1 runs at 921600 8N1 and UART0 at 9600 8N1. Pace requests and wait for
  UART0 output to complete: sustained traffic can overflow buffers because
  the UART rates differ. Disable heartbeat for testing; it re-enables on
  reset. UART0 receive and the reverse direction remain to be tested.
- The main page uses separate On/Off buttons for Relay and UART Heartbeat,
  with no button status reporting. Heartbeat buttons call
  `/uart_heartbeat?enabled=1` or `?enabled=0`.
- The main page's Upgrade button links to the SDK's `/iweb.html` on port 80.
  An experimental port-8080 update page was removed. Its upload to `/` appeared
  to succeed but did not flash firmware; posting to the SDK's
  `/data_success.html` endpoint was not verified through that page.
- `src/app_main.c` calls `uart_init()` after the other module initializers,
  then logs the SDK version and build timestamp. The heartbeat thread replaces
  the former UART boot messages.
- The `/uart` page has a text input and a **Send to UART1** button. It submits
  UTF-8 text (up to 90 bytes) to `/uart1_send`; the callback sends the exact
  bytes through UART1 and displays the send result. It does not append a
  newline.
- The same page now has a separate text input and **Send to UART0** button.
  It sends the entered UTF-8 bytes (up to 90 bytes) through `/uart0_send`,
  using UART0 at 9600 baud, with the result shown on the page. Neither UART
  send action appends a newline.
- UART1's endpoint is `/uart1_send` (renamed from `/uart_send`). Both web
  controls UTF-8 encode the text as hexadecimal in a `hex=` query parameter;
  the firmware validates and decodes up to 90 bytes before sending them
  directly with `hfuart_send()`.
- The OTA flashing path has been tested. UART0 web sending and the heartbeat
  outputs still need hardware verification.
- This confirms debug UART output only. The eventual serial passthrough should
  use the data UART (UART0), not the debug UART (UART1). No Wi-Fi-to-serial or
  Modbus TCP-to-RTU passthrough implementation is present yet.

## Next steps

1. **Hardware verification**
   - Flash `projects/build_lpxx30/HFEASY_UPGRADE.bin`.
   - Verify 20 relay off/on cycles at boot and that the relay ends on.
   - Check the UART1 heartbeat with a 921600-baud monitor and the UART0/CN1
     heartbeat with a 9600-baud monitor.
   - Open `/uart`, send a short test string to each port, and confirm it
     appears on the corresponding UART.
2. **Serial heartbeat verification**
   - Confirm each configured UART receives its heartbeat line every five
     seconds.
   - Verify the main-page On/Off buttons stop and restart both heartbeats and
     that restarting the device enables them again.
   - Remove the diagnostic UART0 heartbeat before connecting a live Modbus RTU
     device.
3. **TCP-to-RTU passthrough**
   - Begin the Wi-Fi/TCP-to-UART0 path for the intended Modbus TCP-to-RTU
     gateway.
