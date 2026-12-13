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

DEFAULT_REGISTER_MAP: dict[str, dict[str, Any]] = {
    "3000": {"name": "PV1 Input Voltage", "scale": 0.1, "unit": "V", "signed": False},
    "3001": {"name": "PV2 Input Voltage", "scale": 0.1, "unit": "V", "signed": False},
    "3002": {"name": "PV3 / Reserved", "scale": 0.1, "unit": "V", "signed": False},
    "3003": {"name": "PV1 Input Current", "scale": 0.01, "unit": "A", "signed": False},
    "3004": {"name": "PV2 Input Current", "scale": 0.01, "unit": "A", "signed": False},
    "3005": {"name": "PV3 / Reserved", "scale": 0.01, "unit": "A", "signed": False},
    "3006": {"name": "PV1 Power / Reserved", "scale": 1.0, "unit": "W", "signed": False},
    "3007": {"name": "PV1 Input Power", "scale": 1.0, "unit": "W", "signed": False},
    "3008": {"name": "PV2 Power / Reserved", "scale": 1.0, "unit": "W", "signed": False},
    "3009": {"name": "PV2 Input Power", "scale": 1.0, "unit": "W", "signed": False},
    "3010": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3011": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3012": {"name": "PV1 Current (alt)", "scale": 0.01, "unit": "A", "signed": True},
    "3013": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3014": {"name": "Grid Voltage", "scale": 0.1, "unit": "V", "signed": False},
    "3015": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3016": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3017": {"name": "Grid Frequency", "scale": 0.01, "unit": "Hz", "signed": False},
    "3018": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3019": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3020": {"name": "Output Current", "scale": 0.01, "unit": "A", "signed": True},
    "3021": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3022": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3023": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3024": {"name": "Active Power", "scale": 1.0, "unit": "W", "signed": True},
    "3025": {"name": "Inverter Temp", "scale": 0.1, "unit": "C", "signed": True},
    "3026": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3027": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3028": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3029": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3030": {"name": "Daily Energy", "scale": 0.01, "unit": "kWh", "signed": False},
    "3031": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3032": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3033": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3034": {"name": "Energy 3034:3035 Hi", "scale": 1.0, "unit": "raw", "signed": False},
    "3035": {"name": "Energy 3034:3035 Lo", "scale": 0.01, "unit": "kWh", "signed": False},
    "3036": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3037": {"name": "Status / Fault Code", "scale": 1.0, "unit": "", "signed": False},
    "3038": {"name": "Energy 3038:3039 Hi", "scale": 1.0, "unit": "raw", "signed": False},
    "3039": {"name": "Energy 3038:3039 Lo", "scale": 0.01, "unit": "kWh", "signed": False},
    "3040": {"name": "Reserved", "scale": 1.0, "unit": "", "signed": False},
    "3041": {"name": "Counter / Metric 3041", "scale": 1.0, "unit": "", "signed": False},
    "3042": {"name": "Counter / Metric 3042", "scale": 1.0, "unit": "", "signed": False},
    "3043": {"name": "Parameter / Limit 3043", "scale": 1.0, "unit": "", "signed": False},
    "3044": {"name": "Parameter / Limit 3044", "scale": 1.0, "unit": "", "signed": False},
    "3045": {"name": "Parameter / Limit 3045", "scale": 1.0, "unit": "", "signed": False},
    "3046": {"name": "Parameter / Limit 3046", "scale": 1.0, "unit": "", "signed": False},
    "3047": {"name": "Parameter / Limit 3047", "scale": 1.0, "unit": "", "signed": False},
    "3048": {"name": "Parameter / Limit 3048", "scale": 1.0, "unit": "", "signed": False},
    "3049": {"name": "Unimplemented / 0xFFFF", "scale": 1.0, "unit": "", "signed": False},
}

CARD_KEYS = [
    ("3024", "Active Power"),
    ("3000", "PV1 Voltage"),
    ("3001", "PV2 Voltage"),
    ("3003", "PV1 Current"),
    ("3004", "PV2 Current"),
    ("3014", "Grid Voltage"),
    ("3017", "Grid Freq"),
    ("3020", "Output Current"),
    ("3025", "Inverter Temp"),
    ("3030", "Daily Energy"),
    ("3034:3035", "Energy 3034:3035"),
    ("3038:3039", "Energy 3038:3039"),
]


def load_or_create_map() -> dict[int, dict[str, Any]]:
    if not MAP_FILE.exists():
        MAP_FILE.write_text(json.dumps(DEFAULT_REGISTER_MAP, indent=2), encoding="utf-8")
    raw_map = json.loads(MAP_FILE.read_text(encoding="utf-8"))
    return {int(k): v for k, v in raw_map.items()}


def to_s16(val: int) -> int:
    return val - 0x10000 if val >= 0x8000 else val


def decode_registers(regs: list[int], reg_map: dict[int, dict[str, Any]]) -> dict[str, dict[str, Any]]:
    decoded: dict[str, dict[str, Any]] = {}
    for offset, raw_val in enumerate(regs):
        addr = START_ADDRESS + offset
        cfg = reg_map.get(addr, {"name": f"Reg {addr}", "scale": 1.0, "unit": "", "signed": False})
        val = to_s16(raw_val) if cfg.get("signed") else raw_val
        scale = float(cfg.get("scale", 1.0))
        decoded[str(addr)] = {
            "addr": str(addr),
            "modscan": f"30{addr}",
            "name": cfg.get("name", f"Reg {addr}"),
            "raw": str(raw_val),
            "scale": scale,
            "value": f"{round(val * scale, 4):g}",
            "unit": cfg.get("unit", ""),
        }

    for hi_addr, lo_addr, label, unit, scale in [
        (3034, 3035, "Combined Energy (3034:3035)", "kWh", 0.01),
        (3038, 3039, "Combined Energy (3038:3039)", "kWh", 0.01),
    ]:
        hi_raw = int(decoded[str(hi_addr)]["raw"])
        lo_raw = int(decoded[str(lo_addr)]["raw"])
        u32_val = (hi_raw << 16) | lo_raw
        key = f"{hi_addr}:{lo_addr}"
        decoded[key] = {
            "addr": key,
            "modscan": f"30{hi_addr}:30{lo_addr}",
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
        self.root.title("KSTAR KSG-5K Modbus RTU Monitor")
        self.root.geometry("1080x720")

        self.reg_map = load_or_create_map()
        self.event_queue: queue.Queue[dict[str, Any]] = queue.Queue()
        self.stop_event = threading.Event()
        self.worker_thread: threading.Thread | None = None

        self.total_polls = 0
        self.valid_polls = 0
        self.card_value_vars: dict[str, tk.StringVar] = {}
        self.card_unit_vars: dict[str, tk.StringVar] = {}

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

        self.reload_map_btn = ttk.Button(top_bar, text="Reload Map JSON", command=self._reload_map)
        self.reload_map_btn.pack(side=tk.LEFT, padx=(0, 12))

        self.status_var = tk.StringVar(value=f"Port: {PORT} @ {BAUDRATE} | Slave: {SLAVE_ID} | Status: Ready")
        ttk.Label(top_bar, textvariable=self.status_var).pack(side=tk.LEFT)

        cards_frame = ttk.LabelFrame(self.root, text="Live Key Measurements", padding=10)
        cards_frame.pack(fill=tk.X, padx=10, pady=(0, 8))

        cols = 4
        for idx, (key, fallback_title) in enumerate(CARD_KEYS):
            r, c = divmod(idx, cols)
            card = ttk.Frame(cards_frame, relief=tk.GROOVE, borderwidth=1, padding=8)
            card.grid(row=r, column=c, padx=5, pady=5, sticky="nsew")
            cards_frame.columnconfigure(c, weight=1)

            title = self.reg_map.get(int(key.split(":")[0]), {}).get("name", fallback_title) if ":" not in key else fallback_title
            ttk.Label(card, text=title, font=("Segoe UI", 9, "bold")).pack(anchor="w")

            val_var = tk.StringVar(value="--")
            unit_var = tk.StringVar(value="")
            self.card_value_vars[key] = val_var
            self.card_unit_vars[key] = unit_var

            row_f = ttk.Frame(card)
            row_f.pack(anchor="w", pady=(2, 0))
            ttk.Label(row_f, textvariable=val_var, font=("Segoe UI", 14, "bold")).pack(side=tk.LEFT)
            ttk.Label(row_f, textvariable=unit_var, font=("Segoe UI", 10)).pack(side=tk.LEFT, padx=(4, 0))

        table_frame = ttk.LabelFrame(self.root, text="All Input Registers (3000–3049 + 32-bit Pairs)", padding=10)
        table_frame.pack(fill=tk.BOTH, expand=True, padx=10, pady=(0, 10))

        columns = ("addr", "modscan", "name", "raw", "scale", "value", "unit")
        self.tree = ttk.Treeview(table_frame, columns=columns, show="headings", height=18)
        headings = {
            "addr": ("Address", 95),
            "modscan": ("ModScan", 115),
            "name": ("Measurement / Register", 260),
            "raw": ("Raw", 110),
            "scale": ("Scale", 80),
            "value": ("Scaled Value", 130),
            "unit": ("Unit", 70),
        }
        for col, (text, width) in headings.items():
            self.tree.heading(col, text=text)
            self.tree.column(col, width=width, anchor="w")

        scrollbar = ttk.Scrollbar(table_frame, orient=tk.VERTICAL, command=self.tree.yview)
        self.tree.configure(yscrollcommand=scrollbar.set)
        self.tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        scrollbar.pack(side=tk.RIGHT, fill=tk.Y)

        # Populate initial rows
        ordered_keys = [str(a) for a in range(START_ADDRESS, START_ADDRESS + COUNT)] + ["3034:3035", "3038:3039"]
        for k in ordered_keys:
            if ":" in k:
                name = f"Combined Energy ({k})"
                modscan = f"30{k.split(':')[0]}:30{k.split(':')[1]}"
                scale = "0.01"
                unit = "kWh"
            else:
                cfg = self.reg_map.get(int(k), {})
                name = cfg.get("name", f"Reg {k}")
                modscan = f"30{k}"
                scale = str(cfg.get("scale", 1.0))
                unit = cfg.get("unit", "")
            self.tree.insert("", tk.END, iid=k, values=(k, modscan, name, "--", scale, "--", unit))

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
            self.event_queue.put({"type": "error", "message": f"Cannot open {PORT} (close ModScan first)."})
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
                    f"[{msg['time']}] Missed poll | Valid: {self.valid_polls}/{self.total_polls} ({rate:.1f}%)"
                )
            elif mtype == "data":
                self.total_polls += 1
                self.valid_polls += 1
                rate = (self.valid_polls / self.total_polls) * 100
                decoded = msg["decoded"]
                self.status_var.set(
                    f"[{msg['time']}] OK | Valid: {self.valid_polls}/{self.total_polls} ({rate:.1f}%)"
                )
                for key, item in decoded.items():
                    if self.tree.exists(key):
                        self.tree.item(
                            key,
                            values=(
                                item["addr"],
                                item["modscan"],
                                item["name"],
                                item["raw"],
                                item["scale"],
                                item["value"],
                                item["unit"],
                            ),
                        )
                for key in self.card_value_vars:
                    if key in decoded:
                        self.card_value_vars[key].set(decoded[key]["value"])
                        self.card_unit_vars[key].set(decoded[key]["unit"])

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
