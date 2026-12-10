import argparse

from pymodbus.client import ModbusSerialClient

parser = argparse.ArgumentParser()
parser.add_argument("com_port", help="serial COM port, e.g. COM5")
parser.add_argument("address", type=int, help="zero-based register address")
parser.add_argument("count", type=int, help="number of registers")
args = parser.parse_args()

client = ModbusSerialClient(port=args.com_port, baudrate=9600, bytesize=8, parity="N", stopbits=1)
if client.connect():
    response = client.read_holding_registers(address=args.address, count=args.count, slave=1)
    print(response.registers if not response.isError() else response)
    client.close()
