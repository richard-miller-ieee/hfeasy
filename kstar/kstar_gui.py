import inspect
import json
import queue
import threading
import time
import tkinter as tk
from tkinter import messagebox, ttk
from datetime import datetime
from pathlib import Path
from typing import Any

from pymodbus.client import ModbusSerialClient
from pymodbus.exceptions import ModbusException

APP_DIR = Path(__file__).resolve().parent
MAP_FILE = APP_DIR / "register_map.json"

PORT = "COM4"
BAUDRATE = 9600
PARITY = "N"
STOPBITS = 1
BYTESIZE = 8
TIMEOUT = 1.5

SLAVE_ID = 1
START_ADDRESS = 3000
COUNT = 50
POLL_INTERVAL = 2.0
RETRIES = 2

GROUPS = [
    "All",
    "PV DC Input",
    "AC Grid Output",
    "System Telemetry & Status",
    "Energy Yield Statistics",
    "Diagnostics & Parameters",
]

CARD_DEFINITIONS = [
    (
        "PV DC Input",
        [
            ("3000", "PV1 Voltage", "V"),
            ("3001", "PV2 Voltage", "V"),
            ("3003", "PV1 Current", "A"),
            ("3004", "PV2 Current", "A"),
            ("3006", "PV1 Power Low", "W"),
            ("3008", "PV2 Power Low", "W"),
        ],
    ),
    (
        "AC Grid Output",
        [
            ("3014", "Grid Voltage R", "V"),
            ("3017", "Grid Freq", "Hz"),
            ("3020", "Output Current R", "A"),
            ("3024", "Active Power", "W"),
            ("3028", "Reactive Power", "VAR"),
            ("3029", "Power Factor", ""),
        ],
    ),
    (
        "System Telemetry & Status",
        [
            ("3025", "Inverter Temp", "C"),
            ("3026", "DC-DC Temp", "C"),
            ("3037", "Status / Fault Code", ""),
            ("3041", "Internal Bus Volt", "V"),
            ("3042", "Leakage Current", "mA"),
            ("3047", "Heatsink Temp", "C"),
        ],
    ),
    (
        "Energy Yield Statistics",
        [
            ("3030", "Daily Energy", "kWh"),
            ("3032:3033", "Monthly Energy", "kWh"),
            ("3034:3035", "Total Energy", "kWh"),
            ("3038:3039", "Cumulative Energy", "kWh"),
            ("3036", "Total Op Time", "h"),
            ("3040", "Total Work Time", "h"),
        ],
    ),
]


def load_or_create_map() -> dict[int, dict[str, Any]]:
    if not MAP_FILE.exists():
        return {}
    raw_map = json.loads(MAP_FILE.read_text(encoding="utf-8"))
    return {int(k): v for k, v in raw_map.items()}


def to_s16(val: int) -> int:
    return val - 0x10000 if val >= 0x8000 else val


def decode_registers(regs: list[int], reg_map: dict[int, dict[str, Any]]) -> dict[str, dict[str, Any]]:
    decoded: dict[str, dict[str, Any]] = {}
    for offset, raw_val in enumerate(regs):
        addr = START_ADDRESS + offset
        cfg = reg_map.get(addr, {"name": f"Reg {addr}", "scale": 1.0, "unit": "", "signed": False, "group": "Diagnostics & Parameters"})
        val = to_s16(raw_val) if cfg.get("signed") else raw_val
        scale = float(cfg.get("scale", 1.0))
        decoded[str(addr)] = {
            "addr": str(addr),
            "modscan": f"30{addr}",
            "group": cfg.get("group", "Diagnostics & Parameters"),
            "name": cfg.get("name", f"Reg {addr}"),
            "raw": str(raw_val),
            "scale": scale,
            "value": f"{round(val * scale, 4):g}",
            "unit": cfg.get("unit", ""),
        }

    for hi_addr, lo_addr, label, unit, scale in [
        (3032, 3033, "Monthly Energy (3032:3033)", "kWh", 0.01),
        (3034, 3035, "Total Energy (3034:3035)", "kWh", 0.01),
        (3038, 3039, "Cumulative Energy (3038:3039)", "kWh", 0.01),
    ]:
        hi_raw = int(decoded[str(hi_addr)]["raw"])
        lo_raw = int(decoded[str(lo_addr)]["raw"])
        u32_val = (hi_raw << 16) | lo_raw
        key = f"{hi_addr}:{lo_addr}"
        decoded[key] = {
            "addr": key,
            "modscan": f"30{hi_addr}:30{lo_addr}",
            "group": "Energy Yield Statistics",
            "name": label,
            "raw": str(u32_val),
            "scale": scale,
            "value": f"{round(u32_val * scale, 4):g}",
            "unit": unit,
        }
    return decoded


def read_input_regs(client: ModbusSerialClient, address: int, count: int, unit_id: int):
    sig = inspect.signature(client.read_input_registers)
    if "device_id" in sig.parameters:
        return client.read_input_registers(address=address, count=count, device_id=unit_id)
    return client.read_input_registers(address=address, count=count, slave=unit_id)


class KstarGuiApp:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title("KSTAR KSG-5K Solar Inverter Register Monitor")
        self.root.geometry("1180x820")

        self.reg_map = load_or_create_map()
        self.event_queue: queue.Queue[dict[str, Any]] = queue.Queue()
        self.stop_event = threading.Event()
        self.worker_thread: threading.Thread | None = None

        self.total_polls = 0
        self.valid_polls = 0
        self.active_group_filter = "All"
        self.card_value_vars: dict[str, tk.StringVar] = {}
        self.card_unit_vars: dict[str, tk.StringVar] = {}
        self.latest_decoded: dict[str, dict[str, Any]] = {}

        self._build_ui()
        self.start_polling()
        self.root.after(150, self._process_queue)
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

    def _build_ui(self) -> None:
        top_bar = ttk.Frame(self.root, padding=10)
        top_bar.pack(fill=tk.X)

        self.start_btn = ttk.Button(top_bar, text="Start Polling", command=self.start_polling)
        self.start_btn.pack(side=tk.LEFT, padx=(0, 6))

        self.stop_btn = ttk.Button(top_bar, text="Stop Polling", command=self.stop_polling)
        self.stop_btn.pack(side=tk.LEFT, padx=(0, 6))

        self.reload_map_btn = ttk.Button(top_bar, text="Reload JSON Map", command=self._reload_map)
        self.reload_map_btn.pack(side=tk.LEFT, padx=(0, 12))

        self.status_var = tk.StringVar(value=f"Port: {PORT} @ {BAUDRATE} | Slave ID: {SLAVE_ID} | Status: Ready")
        ttk.Label(top_bar, textvariable=self.status_var, font=("Segoe UI", 9, "bold")).pack(side=tk.LEFT)

        cards_nb_frame = ttk.Frame(self.root, padding=(10, 0, 10, 5))
        cards_nb_frame.pack(fill=tk.X)

        for group_title, card_list in CARD_DEFINITIONS:
            g_frame = ttk.LabelFrame(cards_nb_frame, text=f" {group_title} ", padding=6)
            g_frame.pack(fill=tk.X, pady=3)

            for col_idx, (key, label_fallback, unit_fallback) in enumerate(card_list):
                c_box = ttk.Frame(g_frame, relief=tk.GROOVE, borderwidth=1, padding=6)
                c_box.grid(row=0, column=col_idx, padx=4, pady=2, sticky="nsew")
                g_frame.columnconfigure(col_idx, weight=1)

                if ":" not in key:
                    cfg = self.reg_map.get(int(key), {})
                    name = cfg.get("name", label_fallback)
                    unit = cfg.get("unit", unit_fallback)
                else:
                    name = label_fallback
                    unit = unit_fallback

                ttk.Label(c_box, text=name, font=("Segoe UI", 8, "bold")).pack(anchor="w")

                val_var = tk.StringVar(value="--")
                unit_var = tk.StringVar(value=unit)
                self.card_value_vars[key] = val_var
                self.card_unit_vars[key] = unit_var

                r_frame = ttk.Frame(c_box)
                r_frame.pack(anchor="w", pady=(2, 0))
                ttk.Label(r_frame, textvariable=val_var, font=("Segoe UI", 12, "bold"), foreground="#0056b3").pack(side=tk.LEFT)
                ttk.Label(r_frame, textvariable=unit_var, font=("Segoe UI", 9)).pack(side=tk.LEFT, padx=(3, 0))

        table_container = ttk.LabelFrame(self.root, text=" Detailed Register Map (Filterable by Group) ", padding=10)
        table_container.pack(fill=tk.BOTH, expand=True, padx=10, pady=(5, 10))

        filter_bar = ttk.Frame(table_container)
        filter_bar.pack(fill=tk.X, pady=(0, 6))

        ttk.Label(filter_bar, text="Filter Group: ", font=("Segoe UI", 9, "bold")).pack(side=tk.LEFT, padx=(0, 6))

        self.filter_buttons = {}
        for grp in GROUPS:
            btn = ttk.Button(filter_bar, text=grp, command=lambda g=grp: self._set_filter(g))
            btn.pack(side=tk.LEFT, padx=2)
            self.filter_buttons[grp] = btn

        columns = ("addr", "modscan", "group", "name", "raw", "scale", "value", "unit")
        self.tree = ttk.Treeview(table_container, columns=columns, show="headings", height=14)
        headings = {
            "addr": ("Address", 75),
            "modscan": ("ModScan", 90),
            "group": ("Group / Type", 170),
            "name": ("Measurement / Parameter", 240),
            "raw": ("Raw", 90),
            "scale": ("Scale", 60),
            "value": ("Scaled Value", 110),
            "unit": ("Unit", 60),
        }
        for col, (text, width) in headings.items():
            self.tree.heading(col, text=text)
            self.tree.column(col, width=width, anchor="w")

        scrollbar = ttk.Scrollbar(table_container, orient=tk.VERTICAL, command=self.tree.yview)
        self.tree.configure(yscrollcommand=scrollbar.set)
        self.tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        scrollbar.pack(side=tk.RIGHT, fill=tk.Y)

        self._populate_initial_table()

    def _set_filter(self, group_name: str) -> None:
        self.active_group_filter = group_name
        self._refresh_table_view()

    def _populate_initial_table(self) -> None:
        all_keys = [str(a) for a in range(START_ADDRESS, START_ADDRESS + COUNT)] + ["3032:3033", "3034:3035", "3038:3039"]
        for k in all_keys:
            if ":" in k:
                hi, lo = k.split(":")
                name = f"Combined Energy ({k})"
                group = "Energy Yield Statistics"
                modscan = f"30{hi}:30{lo}"
                scale = "0.01"
                unit = "kWh"
            else:
                cfg = self.reg_map.get(int(k), {})
                name = cfg.get("name", f"Reg {k}")
                group = cfg.get("group", "Diagnostics & Parameters")
                modscan = f"30{k}"
                scale = str(cfg.get("scale", 1.0))
                unit = cfg.get("unit", "")
            self.latest_decoded[k] = {
                "addr": k,
                "modscan": modscan,
                "group": group,
                "name": name,
                "raw": "--",
                "scale": scale,
                "value": "--",
                "unit": unit,
            }
        self._refresh_table_view()

    def _refresh_table_view(self) -> None:
        for item in self.tree.get_children():
            self.tree.delete(item)

        for key, item in self.latest_decoded.items():
            if self.active_group_filter == "All" or item["group"] == self.active_group_filter:
                self.tree.insert(
                    "",
                    tk.END,
                    iid=key,
                    values=(
                        item["addr"],
                        item["modscan"],
                        item["group"],
                        item["name"],
                        item["raw"],
                        item["scale"],
                        item["value"],
                        item["unit"],
                    ),
                )

    def _reload_map(self) -> None:
        try:
            self.reg_map = load_or_create_map()
            self.status_var.set(f"Reloaded {MAP_FILE.name}")
        except Exception as exc:
            messagebox.showerror("Map Error", f"Failed to reload {MAP_FILE.name}:\n{exc}")

    def start_polling(self) -> None:
        if self.worker_thread and self.worker_thread.is_alive():
            return
        self.stop_event.clear()
        self.start_btn.config(state=tk.DISABLED)
        self.stop_btn.config(state=tk.NORMAL)
        self.worker_thread = threading.Thread(target=self._poll_loop, daemon=True)
        self.worker_thread.start()

    def stop_polling(self) -> None:
        self.stop_event.set()
        self.start_btn.config(state=tk.NORMAL)
        self.stop_btn.config(state=tk.DISABLED)

    def _poll_loop(self) -> None:
        client = ModbusSerialClient(
            port=PORT,
            baudrate=BAUDRATE,
            parity=PARITY,
            stopbits=STOPBITS,
            bytesize=BYTESIZE,
            timeout=TIMEOUT,
        )
        if not client.connect():
            self.event_queue.put({"type": "error", "message": f"Cannot open {PORT} (ensure ModScan / serial tools are closed)."})
            return

        try:
            while not self.stop_event.is_set():
                regs = None
                for attempt in range(RETRIES + 1):
                    if self.stop_event.is_set():
                        break
                    try:
                        resp = read_input_regs(client, START_ADDRESS, COUNT, SLAVE_ID)
                        if not resp.isError() and hasattr(resp, "registers") and len(resp.registers) == COUNT:
                            regs = resp.registers
                            break
                    except ModbusException:
                        pass
                    time.sleep(0.15)

                now_str = datetime.now().strftime("%H:%M:%S")
                if regs is not None:
                    decoded = decode_registers(regs, self.reg_map)
                    self.event_queue.put({"type": "data", "time": now_str, "decoded": decoded})
                else:
                    self.event_queue.put({"type": "miss", "time": now_str})

                deadline = time.monotonic() + POLL_INTERVAL
                while not self.stop_event.is_set() and time.monotonic() < deadline:
                    time.sleep(0.1)
        finally:
            client.close()

    def _process_queue(self) -> None:
        while not self.event_queue.empty():
            msg = self.event_queue.get_nowait()
            mtype = msg.get("type")
            if mtype == "error":
                self.status_var.set(msg["message"])
                self.stop_polling()
            elif mtype == "miss":
                self.total_polls += 1
                rate = (self.valid_polls / self.total_polls) * 100
                self.status_var.set(
                    f"[{msg['time']}] Missed response | Valid: {self.valid_polls}/{self.total_polls} ({rate:.1f}%)"
                )
            elif mtype == "data":
                self.total_polls += 1
                self.valid_polls += 1
                rate = (self.valid_polls / self.total_polls) * 100
                decoded = msg["decoded"]
                self.latest_decoded.update(decoded)
                self.status_var.set(
                    f"[{msg['time']}] Polled OK | Valid: {self.valid_polls}/{self.total_polls} ({rate:.1f}%)"
                )

                for key in self.card_value_vars:
                    if key in decoded:
                        self.card_value_vars[key].set(decoded[key]["value"])
                        self.card_unit_vars[key].set(decoded[key]["unit"])

                for key, item in decoded.items():
                    if self.tree.exists(key):
                        self.tree.item(
                            key,
                            values=(
                                item["addr"],
                                item["modscan"],
                                item["group"],
                                item["name"],
                                item["raw"],
                                item["scale"],
                                item["value"],
                                item["unit"],
                            ),
                        )

        self.root.after(150, self._process_queue)

    def _on_close(self) -> None:
        self.stop_event.set()
        self.root.destroy()


def main() -> None:
    root = tk.Tk()
    KstarGuiApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()

    def _set_filter(self, group_name: str) -> None:
        self.active_group_filter = group_name
        self._refresh_table_view()

    def _populate_initial_table(self) -> None:
        all_keys = [str(a) for a in range(START_ADDRESS, START_ADDRESS + COUNT)] + ["3032:3033", "3034:3035", "3038:3039"]
        for k in all_keys:
            if ":" in k:
                hi, lo = k.split(":")
                name = f"Combined Energy ({k})"
                group = "Energy Yield Statistics"
                modscan = f"30{hi}:30{lo}"
                scale = "0.01"
                unit = "kWh"
            else:
                cfg = self.reg_map.get(int(k), {})
                name = cfg.get("name", f"Reg {k}")
                group = cfg.get("group", "Diagnostics & Parameters")
                modscan = f"30{k}"
                scale = str(cfg.get("scale", 1.0))
                unit = cfg.get("unit", "")
            self.latest_decoded[k] = {
                "addr": k,
                "modscan": modscan,
                "group": group,
                "name": name,
                "raw": "--",
                "scale": scale,
                "value": "--",
                "unit": unit,
            }
        self._refresh_table_view()

    def _refresh_table_view(self) -> None:
        for item in self.tree.get_children():
            self.tree.delete(item)

        for key, item in self.latest_decoded.items():
            if self.active_group_filter == "All" or item["group"] == self.active_group_filter:
                self.tree.insert(
                    "",
                    tk.END,
                    iid=key,
                    values=(
                        item["addr"],
                        item["modscan"],
                        item["group"],
                        item["name"],
                        item["raw"],
                        item["scale"],
                        item["value"],
                        item["unit"],
                    ),
                )

    def _reload_map(self) -> None:
        try:
            self.reg_map = load_or_create_map()
            self.status_var.set(f"Reloaded {MAP_FILE.name}")
        except Exception as exc:
            messagebox.showerror("Map Error", f"Failed to reload {MAP_FILE.name}:\n{exc}")

    def start_polling(self) -> None:
        if self.worker_thread and self.worker_thread.is_alive():
            return
        self.stop_event.clear()
        self.start_btn.config(state=tk.DISABLED)
        self.stop_btn.config(state=tk.NORMAL)
        self.worker_thread = threading.Thread(target=self._poll_loop, daemon=True)
        self.worker_thread.start()

    def stop_polling(self) -> None:
        self.stop_event.set()
        self.start_btn.config(state=tk.NORMAL)
        self.stop_btn.config(state=tk.DISABLED)

    def _poll_loop(self) -> None:
        client = ModbusSerialClient(
            port=PORT,
            baudrate=BAUDRATE,
            parity=PARITY,
            stopbits=STOPBITS,
            bytesize=BYTESIZE,
            timeout=TIMEOUT,
        )
        if not client.connect():
            self.event_queue.put({"type": "error", "message": f"Cannot open {PORT} (ensure ModScan / serial tools are closed)."})
            return

        try:
            while not self.stop_event.is_set():
                regs = None
                for attempt in range(RETRIES + 1):
                    if self.stop_event.is_set():
                        break
                    try:
                        resp = read_input_regs(client, START_ADDRESS, COUNT, SLAVE_ID)
                        if not resp.isError() and hasattr(resp, "registers") and len(resp.registers) == COUNT:
                            regs = resp.registers
                            break
                    except ModbusException:
                        pass
                    time.sleep(0.15)

                now_str = datetime.now().strftime("%H:%M:%S")
                if regs is not None:
                    decoded = decode_registers(regs, self.reg_map)
                    self.event_queue.put({"type": "data", "time": now_str, "decoded": decoded})
                else:
                    self.event_queue.put({"type": "miss", "time": now_str})

                deadline = time.monotonic() + POLL_INTERVAL
                while not self.stop_event.is_set() and time.monotonic() < deadline:
                    time.sleep(0.1)
        finally:
            client.close()

    def _process_queue(self) -> None:
        while not self.event_queue.empty():
            msg = self.event_queue.get_nowait()
            mtype = msg.get("type")
            if mtype == "error":
                self.status_var.set(msg["message"])
                self.stop_polling()
            elif mtype == "miss":
                self.total_polls += 1
                rate = (self.valid_polls / self.total_polls) * 100
                self.status_var.set(
                    f"[{msg['time']}] Missed response | Valid: {self.valid_polls}/{self.total_polls} ({rate:.1f}%)"
                )
            elif mtype == "data":
                self.total_polls += 1
                self.valid_polls += 1
                rate = (self.valid_polls / self.total_polls) * 100
                decoded = msg["decoded"]
                self.latest_decoded.update(decoded)
                self.status_var.set(
                    f"[{msg['time']}] Polled OK | Valid: {self.valid_polls}/{self.total_polls} ({rate:.1f}%)"
                )

                for key in self.card_value_vars:
                    if key in decoded:
                        self.card_value_vars[key].set(decoded[key]["value"])
                        self.card_unit_vars[key].set(decoded[key]["unit"])

                for key, item in decoded.items():
                    if self.tree.exists(key):
                        self.tree.item(
                            key,
                            values=(
                                item["addr"],
                                item["modscan"],
                                item["group"],
                                item["name"],
                                item["raw"],
                                item["scale"],
                                item["value"],
                                item["unit"],
                            ),
                        )

        self.root.after(150, self._process_queue)

    def _on_close(self) -> None:
        self.stop_event.set()
        self.root.destroy()


def main() -> None:
    root = tk.Tk()
    KstarGuiApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
