"""Relay between QEMU's Pebble protocol port and pypkjs that logs the watch's
vibration notifications (QEMU protocol 7), which pypkjs itself drops.

Usage: qemu_tap.py LISTEN_PORT QEMU_PORT LOG_FILE
"""

import socket
import struct
import sys
import threading
import time

QEMU_PROTOCOL_VIBRATION = 7


def pump(src, dst, on_data=None):
    while True:
        data = src.recv(4096)
        if not data:
            break
        if on_data:
            on_data(data)
        dst.sendall(data)


def vibration_logger(log):
    buf = bytearray()

    def on_data(data):
        buf.extend(data)
        while True:
            start = buf.find(b'\xfe\xed')
            if start < 0:
                del buf[:-1]
                return
            del buf[:start]
            if len(buf) < 6:
                return
            protocol, length = struct.unpack('>HH', buf[2:6])
            if len(buf) < 6 + length + 2:
                return
            if protocol == QEMU_PROTOCOL_VIBRATION and length >= 1:
                log.write('%.3f vibe %s\n' % (time.time(), 'on' if buf[6] else 'off'))
            del buf[:6 + length + 2]

    return on_data


def main():
    listen_port, qemu_port, log_path = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
    log = open(log_path, 'a', buffering=1)
    server = socket.socket()
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('127.0.0.1', listen_port))
    server.listen(1)
    while True:
        client, _ = server.accept()
        qemu = socket.create_connection(('127.0.0.1', qemu_port))
        threading.Thread(target=pump, args=(qemu, client, vibration_logger(log)), daemon=True).start()
        pump(client, qemu)
        client.close()
        qemu.close()


main()
