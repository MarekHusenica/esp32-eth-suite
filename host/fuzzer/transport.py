import socket

SOL_PACKET = 263
PACKET_QDISC_BYPASS = 20


class RawEthernetTransport:
    def __init__(self, iface: str):
        self.iface = iface
        self.sock = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)
        try:
            self.sock.setsockopt(SOL_PACKET, PACKET_QDISC_BYPASS, 1)
        except OSError:
            self.sock.bind((iface, 0))
            self.src_mac: bytes = self.sock.getsockname()[4]

    def send(self, frame: bytes) -> bool:
        try:
            self.sock.send(frame)
            return True
        except OSError:
            return False

    def send_sequence(self, frames: list[bytes]) -> int:
        sent = 0
        for frame in frames:
            if self.send(frame):
                sent += 1
        return sent

    def close(self):
        self.sock.close()
