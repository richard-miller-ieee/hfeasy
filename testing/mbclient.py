from pymodbus.client import ModbusSerialClient

client = ModbusSerialClient(port="COM5", baudrate=9600, bytesize=8, parity="N", stopbits=1)
if client.connect():
    response = client.read_holding_registers(address=0, count=2, slave=1)
    print(response.registers if not response.isError() else response)
    client.close()
