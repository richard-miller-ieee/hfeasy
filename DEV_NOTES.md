# Bring-up notes — 2026-12-04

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
- The timestamp is shared by the web footer, startup log, and UART boot
  messages. The shared web layout is used on the pages linked from the main
  page.
- Use `projects/build_lpxx30/HFEASY_UPGRADE.bin` for the web updater.
- Latest WSL build completed and generated both firmware images. A full rebuild
  may report the existing unused `now_s` warning in `src/timer.c`.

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

- nReload was not jumpered during the cold-boot test. The user reports that
  holding the dongle button resets the running code.

## Current UART experiment

- `src/uart.c` provides `uart_init()`, which opens/configures UART1 (debug) at
  921600 8N1 and UART0 (CN1/data) at 9600 8N1. UART open/configuration failures
  are logged. After either port is configured, it starts a low-priority thread
  that sends a distinct CRLF-terminated heartbeat on each configured UART
  immediately and then every five seconds. The UART0 heartbeat is diagnostic
  traffic and must be removed before connecting a live Modbus RTU device.
- `src/app_main.c` calls `uart_init()` after the other module initializers,
  then calls `uart_send_boot_message()` when initialization is complete. The
  boot messages use `BUILD_TIMESTAMP`.
- The `/uart` page has a text input and a **Send to UART1** button. It submits
  UTF-8 text (up to 90 bytes) to `/uart_send`; the callback sends the exact
  bytes through UART1 and displays the send result. It does not append a
  newline.
- The same page now has a separate text input and **Send to UART0** button.
  It sends the entered UTF-8 bytes (up to 90 bytes) through `/uart0_send`,
  using UART0 at 9600 baud, with the result shown on the page. Neither UART
  send action appends a newline.
- The OTA flashing path has been tested. UART0 web sending and the heartbeat
  outputs still need hardware verification.
- This confirms debug UART output only. The eventual serial passthrough should
  use the data UART (UART0), not the debug UART (UART1). No Wi-Fi-to-serial or
  Modbus TCP-to-RTU passthrough implementation is present yet.

## Next steps

1. **Hardware verification**
   - Flash `projects/build_lpxx30/HFEASY_UPGRADE.bin`.
   - Check the UART1 boot line with a 921600-baud monitor and the UART0/CN1 line
     with a 9600-baud monitor.
   - Open `/uart`, send a short test string to each port, and confirm it
     appears on the corresponding UART.
2. **Visible boot notification**
   - Add a short triple LED flash when the application starts, using the
     existing LED helpers/patterns if practical.
   - Confirm it occurs after both power-on and a software/button reset.
3. **Serial heartbeat verification**
   - Confirm each configured UART receives its heartbeat line every five
     seconds.
   - Remove the diagnostic UART0 heartbeat before connecting a live Modbus RTU
     device.
4. **TCP-to-RTU passthrough**
   - Begin the Wi-Fi/TCP-to-UART0 path for the intended Modbus TCP-to-RTU
     gateway.
