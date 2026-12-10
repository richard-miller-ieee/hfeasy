import argparse
import logging
from pymodbus.datastore import ModbusSequentialDataBlock, ModbusSparseDataBlock, ModbusServerContext, ModbusSlaveContext
from pymodbus.server import StartSerialServer

# Enable debug logging to see incoming requests and outgoing responses
logging.basicConfig(level=logging.INFO)

# Define exact 0-based register addresses and dummy solar inverter values
inverter_registers = {
            0: 111,        # Test register 0
            1: 222,        # Test register 1
            5000: 2350,    # Example: Grid Voltage = 235.0 V (scale 0.1)
            5001: 4250,    # Example: AC Output Power = 4250 W
            5002: 185,     # Example: Daily Yield = 18.5 kWh (scale 0.1)
            5010: 0x0001,  # Example 32-bit Total Yield High Word (0x0001E240 = 123,456 Wh)
            5011: 0xE240,  # Example 32-bit Total Yield Low Word
}

# The server context adds one to requested addresses.
datastore_registers = {address + 1: value for address, value in inverter_registers.items()}

# PyModbus 3.9.2 uses di to decide whether to retain the other supplied blocks.
store = ModbusSlaveContext(
    di=ModbusSequentialDataBlock.create(),
    co=ModbusSequentialDataBlock.create(),
    hr=ModbusSparseDataBlock(datastore_registers),
    ir=ModbusSparseDataBlock(datastore_registers),
)

# Register Slave ID 1
context = ModbusServerContext(slaves={1: store}, single=False)

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("com_port", help="serial COM port, e.g. COM4")
    args = parser.parse_args()

    print(f"Starting Modbus RTU Inverter Simulator on {args.com_port} (9600 8N1, Slave ID 1)...")
    StartSerialServer(
        context=context,
        port=args.com_port,
        baudrate=9600,
        bytesize=8,
        parity="N",
        stopbits=1,
)
