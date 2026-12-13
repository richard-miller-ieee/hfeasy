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
- The footer also shows the build's Git origin and HEAD commit. The build
  refreshes these when they change; the commit does not include uncommitted
  changes. Credentials, query strings, and fragments are omitted from the URL.
- Use `projects/build_lpxx30/HFEASY_UPGRADE.bin` for the web updater.
- A full WSL rebuild with `make -B` completed after the recent hardware-feature
  cleanup and generated both firmware images. The build still reports existing
  warnings in GPIO, MQTT, HTTP, and timer code.
- Each OTA generation automatically backs up the existing
  `projects/build_lpxx30/HFEASY_UPGRADE.bin` as `HFEASY_UPGRADE.bin.1`.
  Older backups rotate through `.2` to `.5`, with `.5` discarded when
  replaced. Serial image generation similarly rotates `HFEASY.bin.1` through
  `HFEASY.bin.5` before overwriting `HFEASY.bin`. Serial images and backups
  remain ignored by Git. The current OTA image and its five backups can be
  staged and committed; other build outputs remain ignored. `make clean`
  removes the entire build directory, including the current images and backups. Removing
  tracked images also records deletions in Git until restored or rebuilt.
  Successful OTA packaging removes `HFEASY.bin.lzma` and
  `HFEASY.bin.unlzma`, while retaining the serial-upload image.

## Hardware cleanup

- Buzzer support was removed and committed as `593ad42`.
- Dimmer and software-I²C support, plus standalone LED support, were removed
  and committed as `8c269aa`. The three Keil project files were also deleted
  and remain deleted.
- The output previously identified as a relay is connected to an LED; there is
  no physical relay. Its GPIO slot and polarity setting are unchanged. The
  user reports successful hardware validation after the LED rename.
- The earlier post-cleanup LPB130 build succeeded without the removed standalone
  LED, dimmer, or software-I²C drivers.
- Countdown and cron output timers, their web page and status display were
  removed. Legacy countdown and cron storage remains reserved to preserve
  existing configuration layout. The internal reboot timer remains available.
- The NTP settings page and application time display were removed. The
  timezone field remains reserved for flash compatibility; existing SDK NTP
  settings are not changed by this removal.
- MQTT client, output control and publishing, discovery, configuration page,
  and status display were removed. The legacy MQTT settings slots remain
  reserved to preserve existing flash configuration layout.
- The user reports successful hardware validation of the timer, MQTT and NTP
  cleanup.
- The saved LED power-on setting and its configuration control were removed.
  Its flash slot remains reserved for compatibility. LED initialization now
  starts off, independently of any old saved value. The obsolete LED deinit
  function and inactive reconfiguration blocks were also removed; the user
  reports successful hardware validation.
- Removed unused commented-out log and HTTP dispatch code and the `/hf`
  redirect registration. The HTTP page table reserves a terminating slot
  for its registered callbacks.
- After initialization, the LED pin cycles off/on 20 times, with 100 ms per
  state, and ends on. The final state is synchronized before the Modbus
  listener starts. Other LED
  commands are allowed during the sequence and may be overridden.

## LPB130-only cleanup

- GPIO configuration now uses the LPB130 mapping directly; the former module
  type slot remains reserved to preserve existing flash settings.
- Device type selection and its GPIO presets were removed. The old device
  slot remains reserved, and existing GPIO settings remain editable.
- Legacy LPB100/LPT100 branches, the unused application startup source,
  GPIO deinitialization, unused HTTP redirect, disabled firmware page and
  unused UART-through build flag were removed.
- Friendly name, push-button LED control, toggle-switch support and debounce
  settings were removed. Their legacy flash slots remain reserved.
- A configured push button is sampled for a continuous hold, using the existing
  recovery hold time, to enter recovery mode. Short presses do not control the
  LED. Validate the recovery path on hardware; the dongle button previously
  observed to reset the module may not be a configured GPIO input.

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

- The standalone UART boot message and subsequent optional periodic UART
  heartbeat were removed.
- nReload was not jumpered during the cold-boot test. The user reports that
  holding the dongle button resets the running code.

## Current UART experiment

- `src/uart.c` provides `uart_init()`, which configures UART1 (debug) at
  921600 8N1 and UART0 (CN1/data) at 9600 8N1. The application mirrors log
  messages to UART1 as numbered CRLF-terminated lines while retaining the web
  log. UART initialization and write failures are reported in the web log.
  UART1 output begins after initialization; earlier messages remain web-only.
  The diagnostic UART heartbeat thread, web controls and endpoint have been
  removed.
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
  threads; both application UARTs now use 9600 8N1. Use short binary RTU
  request/response exchanges, waiting for each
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
  The serial client reads input registers (FC04); arguments after the port are
  the zero-based register address and count. The port assignments can change.
- The main page uses separate LED On/Off buttons, with no button status
  reporting.
- The main page's Upgrade button links to the SDK's `/iweb.html` on port 80.
  An experimental port-8080 update page was removed. Its upload to `/` appeared
  to succeed but did not flash firmware; posting to the SDK's
  `/data_success.html` endpoint was not verified through that page.
- `src/app_main.c` calls `uart_init()` before initializing the other application
  components, then starts the TCP listener and logs the SDK version and build
  timestamp.
- The diagnostic UART text-send page and its UART0/UART1 HTTP endpoints have
  been removed. UART0 remains available to the Modbus TCP-to-RTU gateway.
- OTA flashing and the former UART0 web sending were observed on hardware.
  Modbus TCP-to-RTU conversion was added later, as described below.

## TCP listener and Modbus gateway

- The initial TCP port 4001 listener accepted and immediately closed
  connections; the user confirmed it was reachable on hardware.
- One-way TCP-to-UART0 forwarding passed hardware testing with PuTTY in raw
  mode and local line editing forced off. PowerShell also sent individual
  characters and a text burst successfully.
- The former raw listener kept one client connected and forwarded bytes in
  both directions between TCP and UART0 at 9600 8N1. The user reported
  successful ASCII and binary Modbus RTU testing over this bridge.
- `testing/mbclient-rtu-over-tcp.py` uses PyModbus 3.9.2 to send FC04
  input-register requests for device 1 as RTU frames over raw TCP. For example, the
  former raw bridge could be tested with
  `python testing/mbclient-rtu-over-tcp.py 192.168.0.120 4001 0 2` in the
  `modbuspoll` Conda environment with `testing/mbserver.py COM4` running on
  the USB-RS485 adapter. The expected result is `[111, 222]`. The earlier
  FC03 client passed the end-to-end hardware test with the simulator.
- Open ModScan successfully read inverter input register 3000 using FC04,
  zero-based addressing and device ID 1. The earlier FC03 TCP client request
  for address 3001 received exception 02 (illegal data address). The user
  reports the updated FC04 TCP client successfully read the inverter.
- The raw listener has been replaced by a single-client Modbus TCP-to-RTU
  gateway on port 502. It serializes requests on UART0 (9600 8N1), supports
  FC04 input-register reads of 1–125 registers and forwards RTU exceptions.
  Other functions return exception 01, invalid FC04 requests return 03,
  invalid RTU unit IDs return 0A, and UART or response failures return 0B.
  Broadcasts are not supported. Invalid TCP headers close the connection.
- RTU responses have a 1-second deadline and a 20 ms inter-byte timeout.
  After a failed exchange, the gateway discards incoming bytes for a recovery
  interval and waits for UART silence before sending again. A response delayed
  beyond that interval cannot be reliably distinguished from a later response.
- Test with Open ModScan in Modbus TCP mode against the dongle on port 502,
  device ID 1, FC04, address 0 and count 2, with
  `python testing/mbserver.py COM4` connected to UART0 over RS485. Expected
  registers are 111 and 222.
- The user reports successful Open ModScan-to-inverter testing through the
  gateway: device ID 1, FC04, zero-based address 3000, count 20, with 67
  valid responses from 67 polls. The listener is unauthenticated and intended
  for a trusted network only.
- Each complete Modbus TCP request turns the LED pin on; each successfully
  sent response, including an exception, turns it off. A failed send leaves
  the pin on. These direct pin changes do not update the reported LED state;
  fast exchanges may produce a brief indication.
- The `/state` JSON response uses `led_status` instead of `relay_status`.
- Host-side protocol tests can be run in WSL with the command in
  `testing/modbus_proxy_test.c`.

## Next steps

- Validate the Modbus TCP gateway with the RTU simulator and test error cases.
