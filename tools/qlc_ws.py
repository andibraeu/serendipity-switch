#!/usr/bin/env python3
"""QLC+ vom Laptop aus ansprechen, bevor der ESP32 verdrahtet ist.

Beispiele:
  python3 tools/qlc_ws.py --self-test
  python3 tools/qlc_ws.py list 192.168.1.50
  python3 tools/qlc_ws.py start 192.168.1.50 12
  python3 tools/qlc_ws.py stop 192.168.1.50 12
  python3 tools/qlc_ws.py widget 192.168.1.50 4
  python3 tools/qlc_ws.py osc 192.168.1.50 /grobhand/hit
"""

from __future__ import annotations

import argparse
import base64
import os
import socket
import struct
import sys
import threading
import time


def osc_float(path: str, value: float) -> bytes:
    if not path.startswith("/"):
        raise ValueError("OSC-Pfad muss mit / beginnen")
    address = path.encode("ascii") + b"\x00"
    address += b"\x00" * ((4 - len(address) % 4) % 4)
    return address + b",f\x00\x00" + struct.pack("!f", value)


def _read_exact(sock: socket.socket, count: int) -> bytes:
    buf = b""
    while len(buf) < count:
        chunk = sock.recv(count - len(buf))
        if not chunk:
            raise ConnectionError("Verbindung abgebrochen")
        buf += chunk
    return buf


def _read_headers(sock: socket.socket) -> bytes:
    data = b""
    while b"\r\n\r\n" not in data:
        chunk = sock.recv(1)
        if not chunk:
            raise ConnectionError("keine HTTP-Antwort")
        data += chunk
        if len(data) > 8192:
            raise ConnectionError("HTTP-Antwort zu lang")
    return data


class QlcClient:
    def __init__(self, host: str, port: int = 9999, user: str = "", password: str = "", timeout: float = 5):
        self.host = host
        self.port = port
        self.user = user
        self.password = password
        self.timeout = timeout
        self.sock: socket.socket | None = None

    def __enter__(self) -> "QlcClient":
        self.connect()
        return self

    def __exit__(self, *_) -> None:
        self.close()

    def connect(self) -> None:
        sock = socket.create_connection((self.host, self.port), self.timeout)
        sock.settimeout(self.timeout)
        key = base64.b64encode(os.urandom(16)).decode("ascii")
        lines = [
            "GET /qlcplusWS HTTP/1.1",
            f"Host: {self.host}:{self.port}",
            "Upgrade: websocket",
            "Connection: Upgrade",
            f"Sec-WebSocket-Key: {key}",
            "Sec-WebSocket-Version: 13",
        ]
        if self.user:
            token = base64.b64encode(f"{self.user}:{self.password}".encode()).decode("ascii")
            lines.append(f"Authorization: Basic {token}")
        sock.sendall(("\r\n".join(lines) + "\r\n\r\n").encode("ascii"))
        raw = _read_headers(sock)
        status = raw.split(b"\r\n", 1)[0]
        if b" 101 " not in status:
            raise ConnectionError(status.decode("latin1", "replace"))
        self.sock = sock

    def close(self) -> None:
        if self.sock is not None:
            try:
                self.sock.close()
            finally:
                self.sock = None

    def send_text(self, text: str) -> None:
        if self.sock is None:
            raise ConnectionError("nicht verbunden")
        data = text.encode("utf-8")
        mask = os.urandom(4)
        header = bytearray([0x81])
        length = len(data)
        if length < 126:
            header.append(0x80 | length)
        elif length < 65536:
            header.append(0x80 | 126)
            header += struct.pack("!H", length)
        else:
            header.append(0x80 | 127)
            header += struct.pack("!Q", length)
        masked = bytes(byte ^ mask[i % 4] for i, byte in enumerate(data))
        self.sock.sendall(bytes(header) + mask + masked)

    def recv_text(self) -> str:
        if self.sock is None:
            raise ConnectionError("nicht verbunden")
        while True:
            first, second = _read_exact(self.sock, 2)
            opcode = first & 0x0F
            length = second & 0x7F
            if length == 126:
                length = struct.unpack("!H", _read_exact(self.sock, 2))[0]
            elif length == 127:
                length = struct.unpack("!Q", _read_exact(self.sock, 8))[0]
            if second & 0x80:
                mask = _read_exact(self.sock, 4)
                payload = bytes(byte ^ mask[i % 4] for i, byte in enumerate(_read_exact(self.sock, length)))
            else:
                payload = _read_exact(self.sock, length)
            if opcode == 0x1:
                return payload.decode("utf-8", "replace")
            if opcode == 0x8:
                raise ConnectionError("QLC+ hat die Verbindung geschlossen")
            if opcode == 0x9:
                pong = bytearray([0x8A])
                if length < 126:
                    pong.append(0x80 | length)
                else:
                    raise ConnectionError("Ping zu lang")
                mask = os.urandom(4)
                pong += mask
                pong += bytes(byte ^ mask[i % 4] for i, byte in enumerate(payload))
                self.sock.sendall(pong)


def _ask(host: str, port: int, user: str, password: str, message: str) -> str:
    with QlcClient(host, port, user, password) as client:
        client.send_text(message)
        return client.recv_text()


def _send(host: str, port: int, user: str, password: str, messages: list[str], gap: float = 0.12) -> None:
    with QlcClient(host, port, user, password) as client:
        for index, message in enumerate(messages):
            if index:
                time.sleep(gap)
            client.send_text(message)
        time.sleep(0.05)


def _print_pairs(raw: str) -> None:
    parts = raw.split("|")
    start = 2 if parts and parts[0] == "QLC+API" else 0
    if len(parts) < start + 2:
        print(raw)
        return
    for index in range(start, len(parts) - 1, 2):
        if parts[index] == "":
            continue
        print(f"{parts[index]:>6}  {parts[index + 1]}")


def _send_osc(host: str, port: int, path: str) -> None:
    packet_on = osc_float(path, 1.0)
    packet_off = osc_float(path, 0.0)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.sendto(packet_on, (host, port))
        sock.sendto(packet_off, (host, port))
    finally:
        sock.close()
    print(f"OSC {path} an {host}:{port}")


def self_test() -> None:
    on = osc_float("/grobhand/hit", 1.0)
    off = osc_float("/grobhand/hit", 0.0)
    short = osc_float("/ab", 1.0)
    if on.hex() != "2f67726f6268616e642f6869740000002c6600003f800000":
        raise SystemExit("OSC-Paket für 1.0 stimmt nicht")
    if off.hex() != "2f67726f6268616e642f6869740000002c66000000000000":
        raise SystemExit("OSC-Paket für 0.0 stimmt nicht")
    if short.hex() != "2f6162002c6600003f800000":
        raise SystemExit("OSC-Paket für /ab stimmt nicht")

    server = socket.socket()
    server.bind(("127.0.0.1", 0))
    port = server.getsockname()[1]
    server.listen(1)
    server.settimeout(3)
    seen: dict[str, object] = {}

    def serve() -> None:
        conn, _ = server.accept()
        conn.settimeout(3)
        try:
            head = _read_headers(conn)
            seen["auth"] = b"Authorization: Basic " in head
            seen["path"] = b"GET /qlcplusWS " in head
            conn.sendall(
                b"HTTP/1.1 101 Switching Protocols\r\n"
                b"Upgrade: websocket\r\n"
                b"Connection: Upgrade\r\n"
                b"Sec-WebSocket-Accept: test\r\n\r\n"
            )
            frame = _read_exact(conn, 2)
            if frame[0] != 0x81 or not (frame[1] & 0x80):
                raise RuntimeError("Client-Frame ist nicht maskiertes Text")
            length = frame[1] & 0x7F
            mask = _read_exact(conn, 4)
            payload = bytes(byte ^ mask[i % 4] for i, byte in enumerate(_read_exact(conn, length)))
            seen["payload"] = payload
            reply = b"QLC+API|getFunctionsList|7|Blitz"
            conn.sendall(bytes([0x81, len(reply)]) + reply)
        finally:
            conn.close()

    thread = threading.Thread(target=serve)
    thread.start()
    try:
        with QlcClient("127.0.0.1", port, user="licht", password="geheim", timeout=3) as client:
            client.send_text("QLC+API|getFunctionsList")
            reply = client.recv_text()
    finally:
        thread.join(3)
        server.close()

    if seen.get("payload") != b"QLC+API|getFunctionsList":
        raise SystemExit(f"Payload falsch: {seen.get('payload')!r}")
    if not seen.get("auth") or not seen.get("path"):
        raise SystemExit("Handshake unvollständig")
    if reply != "QLC+API|getFunctionsList|7|Blitz":
        raise SystemExit(f"Antwort falsch: {reply!r}")
    print("Werkzeugtest in Ordnung")


def main() -> None:
    if "--self-test" in sys.argv:
        self_test()
        return

    parser = argparse.ArgumentParser(description="QLC+ per WebSocket oder OSC auslösen")
    parser.add_argument("command", choices=("list", "widgets", "start", "stop", "widget", "osc"))
    parser.add_argument("host")
    parser.add_argument("target", nargs="?", help="Funktions-ID, Widget-ID oder OSC-Pfad")
    parser.add_argument("--port", type=int, default=9999)
    parser.add_argument("--osc-port", type=int, default=7700)
    parser.add_argument("--user", default="")
    parser.add_argument("--password", default="")
    args = parser.parse_args()

    if args.command == "osc":
        if not args.target:
            raise SystemExit("OSC-Pfad fehlt, zum Beispiel /grobhand/hit")
        _send_osc(args.host, args.osc_port, args.target)
        return

    if args.command in ("start", "stop", "widget") and not args.target:
        raise SystemExit("ID fehlt")

    if args.command == "list":
        _print_pairs(_ask(args.host, args.port, args.user, args.password, "QLC+API|getFunctionsList"))
        return
    if args.command == "widgets":
        _print_pairs(_ask(args.host, args.port, args.user, args.password, "QLC+API|getWidgetsList"))
        return
    if args.command == "start":
        _send(args.host, args.port, args.user, args.password, [f"QLC+API|setFunctionStatus|{args.target}|1"])
    elif args.command == "stop":
        _send(args.host, args.port, args.user, args.password, [f"QLC+API|setFunctionStatus|{args.target}|0"])
    else:
        _send(
            args.host,
            args.port,
            args.user,
            args.password,
            [f"{args.target}|255", f"{args.target}|0"],
        )
    print("gesendet")


if __name__ == "__main__":
    main()
