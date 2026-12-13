# HFeasy - Modbus Gateway

HFeasy is firmware for LPB130-family Wi-Fi modules. It provides a small web
administration interface and a Modbus TCP-to-RTU gateway for communicating
with serial Modbus devices.

## Features

- Wi-Fi configuration for AP, station, or AP+station operation
- Network configuration for DHCP or a static IP, subnet, gateway, and DNS
- HTTP administration on port 8080, with optional basic authentication and CORS
- Web-based configuration, status, logs, restart, and firmware updates
- LPB130 GPIO mapping and configurable LED polarity
- Continuous hold of a configured push button to enter recovery mode
- UART1 diagnostics at 921600 8N1 and UART0 at 9600 8N1
- A Modbus TCP listener on port 502
- Modbus RTU gateway support for FC04 input-register reads
- RTU exception forwarding and gateway exception codes for invalid requests or
  unit/transport failures

The Modbus gateway accepts TCP requests, sends FC04 requests over UART0/RS485,
and returns the RTU response as a Modbus TCP response. Reads support 1–125
registers. Other function codes and invalid frames are rejected by the gateway.
The listener is intended for use on a trusted network and supports only one
concurrent client. The Status page shows the listener state and connected client.

## Web Interface

After flashing the device, open `http://<device-ip>:8080/`. The main interface
links to configuration, status, log, and firmware controls. Configuration
changes can be saved to flash and the device restarted from the interface.

![HFeasy web interface](screenshots/web-ui.png)

OTA firmware updates are also supported.

HTTP authentication is optional and can be enabled from the device
configuration.

## Initial Serial Installation

1. Ground nReload and connect a serial adapter to UART1 at 921600 baud, 8N1.
2. Press Enter while power cycling the module.
3. Select `S` from the bootloader menu and upload the serial firmware using
   XMODEM.
4. Disconnect nReload from ground and power cycle the module.
5. Connect to the new Wi-Fi network and open `http://10.10.100.254:8080/`.

## Recovery Mode

If a push button is configured, holding it continuously for the configured
recovery time resets configuration and switches the module to access-point
mode. The default recovery hold time is 3 seconds.

## Building

The firmware is built with the GNU Make project at the repository root:

```sh
make
```

The Makefile targets the LPB130/LPx30 SDK and produces serial and OTA images
under `projects/build_lpxx30/`.

## Credits

Based on the original [HFeasy project](https://github.com/ljalves/hfeasy)
by Luis Alves.
