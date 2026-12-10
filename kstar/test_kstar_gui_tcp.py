import queue
import socket
import struct
import threading
import unittest
from unittest.mock import patch

import kstar_gui_tcp as monitor


def make_app(host: str, port: int) -> monitor.KstarTcpGuiApp:
    app = monitor.KstarTcpGuiApp.__new__(monitor.KstarTcpGuiApp)
    app.host = host
    app.port = port
    app.event_queue = queue.Queue()
    app.stop_event = threading.Event()
    app.reg_map = {3025: {"signed": True}}
    return app


def receive_exact(conn: socket.socket, size: int) -> bytes:
    data = b""
    while len(data) < size:
        part = conn.recv(size - len(data))
        if not part:
            raise EOFError("connection closed before complete request")
        data += part
    return data


class TcpMonitorTests(unittest.TestCase):
    def test_tcp_request_and_decoded_response(self) -> None:
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        listener.settimeout(3)
        requests: queue.Queue[tuple[int, int, bytes]] = queue.Queue()
        errors: queue.Queue[Exception] = queue.Queue()

        def serve() -> None:
            try:
                with listener.accept()[0] as conn:
                    conn.settimeout(3)
                    tx, protocol, length, unit = struct.unpack(">HHHB", receive_exact(conn, 7))
                    pdu = receive_exact(conn, length - 1)
                    requests.put((protocol, unit, pdu))
                    regs = [0] * 50
                    regs[25] = 65526
                    regs[34:36] = [1, 2]
                    body = bytes([4, 100]) + struct.pack(">50H", *regs)
                    conn.sendall(struct.pack(">HHHB", tx, 0, len(body) + 1, unit) + body)
            except Exception as exc:
                errors.put(exc)

        server = threading.Thread(target=serve)
        server.start()
        app = make_app("127.0.0.1", listener.getsockname()[1])
        worker = threading.Thread(target=app._poll_loop)
        worker.start()
        try:
            msg = app.event_queue.get(timeout=5)
            self.assertEqual(msg["type"], "data")
            self.assertEqual(requests.get(timeout=3), (0, 1, struct.pack(">BHH", 4, 3000, 50)))
            self.assertEqual(msg["decoded"]["3025"]["value"], "-10")
            self.assertEqual(msg["decoded"]["3034:3035"]["value"], "655.38")
        finally:
            app.stop_event.set()
            worker.join(5)
            server.join(5)
            listener.close()
        self.assertFalse(worker.is_alive())
        self.assertFalse(server.is_alive())
        self.assertTrue(errors.empty(), list(errors.queue))

    def test_connection_failure_is_reported_and_closed(self) -> None:
        app = make_app("127.0.0.1", 502)
        with patch.object(monitor, "ModbusTcpClient") as client_class:
            client = client_class.return_value
            client.connect.return_value = False
            app._poll_loop()
            client.close.assert_called_once()
        self.assertEqual(app.event_queue.get_nowait()["type"], "error")

    def test_modbus_errors_are_retried_and_reported_as_misses(self) -> None:
        app = make_app("127.0.0.1", 502)

        class ErrorResponse:
            def isError(self) -> bool:
                return True

        class Client:
            def __init__(self) -> None:
                self.calls: list[tuple[int, int, int]] = []
                self.closed = False

            def connect(self) -> bool:
                return True

            def read_input_registers(self, address: int, *, count: int, device_id: int) -> ErrorResponse:
                self.calls.append((address, count, device_id))
                return ErrorResponse()

            def close(self) -> None:
                self.closed = True

        client = Client()
        with patch.object(monitor, "ModbusTcpClient", return_value=client), self.assertLogs(level="WARNING"):
            worker = threading.Thread(target=app._poll_loop)
            worker.start()
            try:
                msg = app.event_queue.get(timeout=5)
            finally:
                app.stop_event.set()
                worker.join(5)
        self.assertFalse(worker.is_alive())
        self.assertEqual(msg["type"], "miss")
        self.assertEqual(client.calls, [(3000, 50, 1)] * 3)
        self.assertTrue(client.closed)


if __name__ == "__main__":
    unittest.main()
