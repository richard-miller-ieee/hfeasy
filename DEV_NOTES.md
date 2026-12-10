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
- Each OTA generation automatically backs up the existing
  `projects/build_lpxx30/HFEASY_UPGRADE.bin` as `HFEASY_UPGRADE.bin.1`.
  Older backups rotate through `.2` to `.5`, with `.5` discarded when
  replaced. The current OTA image and these five backups can be staged and
  committed; other build outputs remain ignored. `make clean` removes the
  entire build directory, including the current image and backups. Removing
  tracked images also records deletions in Git until restored or rebuilt.
  Successful OTA packaging removes `HFEASY.bin.lzma` and
  `HFEASY.bin.unlzma`, while retaining the serial-upload image.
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

- The standalone UART boot message was subsequently removed; the optional
  periodic heartbeat provides a UART health indication.
- nReload was not jumpered during the cold-boot test. The user reports that
  holding the dongle button resets the running code.

## Current UART experiment

- `src/uart.c` provides `uart_init()`, which opens/configures UART1 (debug) and
  UART0 (CN1/data) at 9600 8N1. The boot ROM banner uses 921600 baud; this
  application setting does not change the bootloader. UART open/configuration
  failures are logged. After either port is configured, it starts a low-priority thread
  that sends a distinct CRLF-terminated heartbeat on each configured UART
  every five seconds when enabled. The UART0 heartbeat is diagnostic
  traffic and must be removed before connecting a live Modbus RTU device.
- The main page can enable or disable both UART heartbeats. The setting is
  disabled on startup and is not saved across resets; changes take effect at
  the next heartbeat check, although a send already in progress may finish.
- Passthrough experiment stages 1 (idle thread) and 2 (UART1 echo) passed
  hardware testing. Stage 3 tested raw UART0 echo. Initial testing showed
  the UART0 heartbeat but no echo; the FTDI loopback passed and the user confirmed the
  UART0 RX wiring had worked previously. At 9600 8N1, individual characters
  echo correctly, but a burst is garbled and 500 ms spacing was not reliable.
  At 200 ms spacing, the logged bytes matched the input but the echo was
  garbled; UART0 heartbeat and web sends were clean.
  A temporary 20 ms delay before each byte improved echo at 20 ms spacing and
  slower, but 10 ms spacing still garbled. The dongle has discrete RS485
  direction sensing. Buffering until a 20 ms idle gap echoed typed text but
  pasted text remained partly garbled. Real binary RTU traffic was not
  verified; the user chose to proceed to UART1-to-UART0 forwarding.
- Stage 4 forwarded raw UART1 input to UART0 without Modbus processing; the
  user reports that one-way forwarding worked in hardware. During that test,
  UART1 ran at 921600 8N1 and UART0 at 9600 8N1; sustained traffic could
  overflow buffers because the UART rates differed.
- The UART0-to-UART1-only test replaced stage 4 temporarily.
  The user reports that forwarding works in hardware after correcting UART1
  cabling. UART0 input was tested over RS485 at 9600 8N1 and UART1 output at
  921600 8N1.
- The previous test forwarded raw bytes in both directions using separate
  threads; both application UARTs now use 9600 8N1. Keep heartbeat disabled
  and use short binary RTU request/response exchanges, waiting for each
  response before sending another request. There is no framing, flow control,
  collision prevention or TCP support in that test. The user reports bidirectional
  hardware validation passed both with and without 1 ms sleeps after receive
  timeouts.
  UART-to-UART forwarding is disabled in the current TCP experiment.
- Modbus RTU testing used `testing/mbserver.py` with PyModbus 3.9.2 in the
  Windows `modbuspoll` Conda environment. Both `testing/mbclient.py` and
  Open ModScan communicated with the server first over crossed FTDI adapters,
  then through FTDI -> dongle UART1 -> dongle RS485 -> USB-RS485 adapter.
  The user reports both clients communicated through the dongle.
- The simulator uses device ID 1 and 9600 8N1. Its input and holding registers
  use zero-based addresses: 0-1 contain 111 and 222; 5000-5002 contain 2350,
  4250 and 185; 5010-5011 contain 1 and 57920. Read these as separate ranges
  because the intervening addresses are not defined. On the direct FTDI
  connection, Open ModScan returned all these values using FC04. Its counters
  later showed 149 polls and 145 valid responses; the difference is
  unexplained. FC03 was not verified with Open ModScan.
- Supply serial ports as command-line arguments, for example
  `python testing/mbserver.py COM4` and `python testing/mbclient.py COM5 0 2`.
  The client arguments after the port are the zero-based register address and
  count. The port assignments can change.
- The main page uses separate On/Off buttons for Relay and UART Heartbeat,
  with no button status reporting. Heartbeat buttons call
  `/uart_heartbeat?enabled=1` or `?enabled=0`.
- The main page's Upgrade button links to the SDK's `/iweb.html` on port 80.
  An experimental port-8080 update page was removed. Its upload to `/` appeared
  to succeed but did not flash firmware; posting to the SDK's
  `/data_success.html` endpoint was not verified through that page.
- `src/app_main.c` calls `uart_init()` before starting the TCP listener,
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
- OTA flashing, UART0 web sending, and both heartbeat outputs have been
  observed on hardware. Modbus TCP-to-RTU conversion is not implemented.

## TCP listener experiment

- The initial TCP port 4001 listener accepted and immediately closed
  connections; the user confirmed it was reachable on hardware.
- One-way TCP-to-UART0 forwarding passed hardware testing with PuTTY in raw
  mode and local line editing forced off. PowerShell also sent individual
  characters and a text burst successfully.
- The listener now keeps one client connected and forwards raw bytes in both
  directions between TCP and UART0 at 9600 8N1. Both UART-to-UART forwarding
  directions are disabled. Socket and UART errors are logged and end the
  affected connection. The user reports that ASCII forwarding passed in both
  directions between PuTTY and Tera Term via the dongle and USB-RS485 adapter.
  The user also reports successful binary Modbus RTU testing over raw TCP.
- `testing/mbclient-rtu-over-tcp.py` uses PyModbus 3.9.2 to send FC03
  requests for device 1 as RTU frames over raw TCP. For example, run
  `python testing/mbclient-rtu-over-tcp.py 192.168.0.120 4001 0 2` in the
  `modbuspoll` Conda environment with `testing/mbserver.py COM4` running on
  the USB-RS485 adapter. The expected result is `[111, 222]`; the user reports
  that the end-to-end hardware test passed.
- To test, connect a raw TCP client to the dongle's IP address on port 4001
  and exchange short ASCII text with the RS485 adapter at UART0. Keep the
  heartbeat disabled and avoid other UART0 sends during the test.
  The listener is unauthenticated and is intended for a trusted development
  network only.

## Next steps

- Consider a virtual COM port for Open ModScan testing over the raw TCP bridge.
- Remove the diagnostic UART0 heartbeat before connecting a live Modbus RTU
  device.
- Test communication with the inverter during daylight, confirming its
  RS485 settings, Modbus device ID and register addresses.
- Explore the Wi-Fi/TCP-to-UART0 path for the intended Modbus TCP-to-RTU
  gateway.
