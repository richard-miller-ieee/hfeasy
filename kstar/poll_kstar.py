import json
import time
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


def load_or_create_map() -> dict[int, dict[str, Any]]:
    if not MAP_FILE.exists():
        return {}
    raw_map = json.loads(MAP_FILE.read_text(encoding="utf-8"))
    return {int(k): v for k, v in raw_map.items()}


def to_s16(val: int) -> int:
    return val - 0x10000 if val >= 0x8000 else val


def decode_registers(regs: list[int], reg_map: dict[int, dict[str, Any]]) -> dict[Any, dict[str, Any]]:
    decoded: dict[Any, dict[str, Any]] = {}
    for offset, raw_val in enumerate(regs):
        addr = START_ADDRESS + offset
        cfg = reg_map.get(addr, {"name": f"Reg {addr}", "scale": 1.0, "unit": "", "signed": False, "group": "Diagnostics & Parameters"})
        val = to_s16(raw_val) if cfg.get("signed") else raw_val
        scale = float(cfg.get("scale", 1.0))
        decoded[addr] = {
            "raw_u16": raw_val,
            "value": round(val * scale, 4),
            "unit": cfg.get("unit", ""),
            "name": cfg.get("name", f"Reg {addr}"),
            "group": cfg.get("group", "Diagnostics & Parameters"),
        }

    for hi_addr, lo_addr, label, unit, scale in [
        (3032, 3033, "Monthly Energy (3032:3033)", "kWh", 0.01),
        (3034, 3035, "Total Energy (3034:3035)", "kWh", 0.01),
        (3038, 3039, "Cumulative Energy (3038:3039)", "kWh", 0.01),
    ]:
        if hi_addr in decoded and lo_addr in decoded:
            u32_val = (decoded[hi_addr]["raw_u16"] << 16) | decoded[lo_addr]["raw_u16"]
            decoded[f"{hi_addr}:{lo_addr}"] = {
                "raw_u16": u32_val,
                "value": round(u32_val * scale, 4),
                "unit": unit,
                "name": label,
                "group": "Energy Yield Statistics",
            }
    return decoded


def poll_registers(client: ModbusSerialClient) -> list[int] | None:
    for attempt in range(RETRIES + 1):
        try:
            resp = client.read_input_registers(
                address=START_ADDRESS,
                count=COUNT,
                device_id=SLAVE_ID,
            )
            if resp.isError():
                print(f"[{datetime.now().isoformat(timespec='seconds')}] Modbus error: {resp}")
                return None
            if hasattr(resp, "registers") and len(resp.registers) == COUNT:
                return resp.registers
        except ModbusException as exc:
            if attempt == RETRIES:
                print(f"[{datetime.now().isoformat(timespec='seconds')}] Bus exception: {exc}")
        time.sleep(0.15)
    return None


def main() -> None:
    reg_map = load_or_create_map()
    client = ModbusSerialClient(
        port=PORT,
        baudrate=BAUDRATE,
        parity=PARITY,
        stopbits=STOPBITS,
        bytesize=BYTESIZE,
        timeout=TIMEOUT,
    )

    if not client.connect():
        print(f"Failed to open {PORT}. Ensure Open ModScan is closed and {PORT} is available.")
        return

    print(f"App folder: {APP_DIR}")
    print(f"Register map: {MAP_FILE}")
    print(f"Polling {COUNT} input registers from {START_ADDRESS} on {PORT} (Slave ID {SLAVE_ID})...")

    total_polls = 0
    valid_responses = 0

    try:
        while True:
            total_polls += 1
            regs = poll_registers(client)
            now = datetime.now().isoformat(timespec="seconds")

            if regs is not None:
                valid_responses += 1
                rate = (valid_responses / total_polls) * 100
                data = decode_registers(regs, reg_map)

                pv_info = f"[DC] PV1: {data[3000]['value']}V {data[3003]['value']}A | PV2: {data[3001]['value']}V {data[3004]['value']}A"
                ac_info = f"[AC] {data[3014]['value']}V {data[3017]['value']}Hz {data[3020]['value']}A | Active Power: {data[3024]['value']}W"
                sys_info = f"[SYS] Temp: {data[3025]['value']}C | Status: {data[3037]['value']}"
                energy_info = f"[YIELD] Daily: {data[3030]['value']}kWh | Total: {data['3034:3035']['value']}kWh"

                print(f"[{now}] Valid {valid_responses}/{total_polls} ({rate:.1f}%)")
                print(f"   {pv_info}")
                print(f"   {ac_info}")
                print(f"   {sys_info}")
                print(f"   {energy_info}")
            else:
                rate = (valid_responses / total_polls) * 100
                print(f"[{now}] No valid response | Valid {valid_responses}/{total_polls} ({rate:.1f}%)")

            time.sleep(POLL_INTERVAL)
    except KeyboardInterrupt:
        print("\nStopped polling.")
    finally:
        client.close()


if __name__ == "__main__":
    main()
