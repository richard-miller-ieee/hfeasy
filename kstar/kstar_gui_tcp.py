"""KSTAR inverter monitor using Modbus TCP.

Run with: python kstar_gui_tcp.py --host 192.168.1.100 --port 502
"""

import argparse
import inspect
import logging
import tkinter as tk
from datetime import datetime

from pymodbus.client import ModbusTcpClient
from pymodbus.exceptions import ModbusException

from kstar_gui import (
    COUNT,
    POLL_INTERVAL,
    RETRIES,
    SLAVE_ID,
    START_ADDRESS,
    TIMEOUT,
    KstarGuiApp,
    decode_registers,
)


class KstarTcpGuiApp(KstarGuiApp):
    def __init__(self, root: tk.Tk, host: str, port: int) -> None:
        self.host = host
        self.port = port
        super().__init__(root)
        self.root.title("KSTAR KSG-5K Solar Inverter Register Monitor - Modbus TCP")

    def _build_ui(self) -> None:
        super()._build_ui()
        self.status_var.set(f"TCP: {self.host}:{self.port} | Slave ID: {SLAVE_ID} | Status: Ready")

    def _poll_loop(self) -> None:
        client = ModbusTcpClient(self.host, port=self.port, timeout=TIMEOUT, retries=0)
        try:
            try:
                connected = client.connect()
            except (ModbusException, OSError) as exc:
                self.event_queue.put({"type": "error", "message": f"Cannot connect to {self.host}:{self.port}: {exc}"})
                return
            if not connected:
                self.event_queue.put({"type": "error", "message": f"Cannot connect to {self.host}:{self.port}."})
                return

            id_parameter = "device_id" if "device_id" in inspect.signature(client.read_input_registers).parameters else "slave"
            while not self.stop_event.is_set():
                regs = None
                for attempt in range(RETRIES + 1):
                    if self.stop_event.is_set():
                        break
                    try:
                        resp = client.read_input_registers(
                            address=START_ADDRESS, count=COUNT, **{id_parameter: SLAVE_ID}
                        )
                        if not resp.isError() and hasattr(resp, "registers") and len(resp.registers) == COUNT:
                            regs = resp.registers
                            break
                        logging.warning("Invalid Modbus response from %s:%s: %s", self.host, self.port, resp)
                    except (ModbusException, OSError) as exc:
                        logging.warning("Modbus request to %s:%s failed: %s", self.host, self.port, exc)
                    if attempt < RETRIES:
                        self.stop_event.wait(0.15)

                if self.stop_event.is_set():
                    break
                now_str = datetime.now().strftime("%H:%M:%S")
                if regs is not None:
                    decoded = decode_registers(regs, self.reg_map)
                    self.event_queue.put({"type": "data", "time": now_str, "decoded": decoded})
                else:
                    self.event_queue.put({"type": "miss", "time": now_str})
                self.stop_event.wait(POLL_INTERVAL)
        finally:
            client.close()


def tcp_port(value: str) -> int:
    try:
        port = int(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("port must be an integer") from exc
    if not 1 <= port <= 65535:
        raise argparse.ArgumentTypeError("port must be between 1 and 65535")
    return port


def main() -> None:
    parser = argparse.ArgumentParser(description="Monitor a KSTAR inverter over Modbus TCP.")
    parser.add_argument("--host", "--ip", required=True, help="gateway IP address or hostname")
    parser.add_argument("--port", type=tcp_port, default=502, help="gateway TCP port (default: 502)")
    args = parser.parse_args()

    root = tk.Tk()
    KstarTcpGuiApp(root, args.host, args.port)
    root.mainloop()


if __name__ == "__main__":
    main()
