import argparse

from pymodbus.client import ModbusTcpClient
from pymodbus.framer import FramerType

parser = argparse.ArgumentParser()
parser.add_argument("host", help="dongle IP address")
parser.add_argument("port", type=int, help="dongle TCP port")
parser.add_argument("address", type=int, help="zero-based register address")
parser.add_argument("count", type=int, help="number of registers")
args = parser.parse_args()

client = ModbusTcpClient(args.host, port=args.port, framer=FramerType.RTU)
if not client.connect():
    raise SystemExit(f"Failed to connect to {args.host}:{args.port}.")

try:
    response = client.read_holding_registers(address=args.address, count=args.count, slave=1)
    if response.isError():
        raise SystemExit(f"Modbus request failed: {response}")
    print(response.registers)
finally:
    client.close()
