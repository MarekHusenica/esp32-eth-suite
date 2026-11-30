import argparse
import socket
import struct
import sys
import time
from pathlib import Path

DEFAULT_ETH_TYPE = 0x88B5  # Local Experimental ETH


def parse_mac(mac_str: str) -> bytes:
    mac_len = 6
    mac_base = 16

    parts = mac_str.split(":")
    if len(parts) != mac_len:
        raise ValueError(f"Invalid MAC address: {mac_str}")
    return bytes(int(p, mac_base) for p in parts)


def get_iface_mac(iface: str) -> bytes:
    mac_path = Path(f"/sys/class/net/{iface}/address")
    return parse_mac(mac_path.read_text(encoding="utf-8").strip())


def build_frame(
    dst_mac: bytes, src_mac: bytes, ethertype: int, payload_size: int, seq: int
) -> bytes:
    header = struct.pack("!6s6sH", dst_mac, src_mac, ethertype)
    seq_bytes = struct.pack("!I", seq)
    pad_len = max(0, payload_size - len(seq_bytes))
    payload = seq_bytes + (b"\xaa" * pad_len)
    return header + payload


def main() -> None:
    parser = argparse.ArgumentParser(description="Ethernet Packet Generator")
    parser.add_argument("--iface", default="veth0", help="Network interface (default = veth0)")
    parser.add_argument(
        "--dst_mac",
        default="ff:ff:ff:ff:ff:ff",
        help="Destination MAC (default: broadcast ff:ff:ff:ff:ff:ff)",
    )
    parser.add_argument("--size", type=int, default=64, help="Payload size in bytes (default: 64)")
    parser.add_argument("--count", type=int, default=10, help="Number of packets (0 = infinite)")
    parser.add_argument(
        "--interval", type=float, default=0.5, help="Seconds between packets (default: 0.5)"
    )
    args = parser.parse_args()

    try:
        src_mac = get_iface_mac(args.iface)
        dst_mac = parse_mac(args.dst_mac)
    except (FileNotFoundError, ValueError) as e:
        print(f"[ERROR] {e}", file=sys.stderr)
        sys.exit(1)

    try:
        sock = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)
        sock.bind((args.iface, 0))
    except PermissionError:
        print("[ERROR] Raw sockets require root. Run with sudo.", file=sys.stderr)
        sys.exit(1)

    print(f"[INFO] Sending raw frames on {args.iface} -> {args.dst_mac} (Press Ctrl + C to end.)")
    sent = 0

    with sock:
        try:
            while args.count == 0 or sent < args.count:
                frame = build_frame(dst_mac, src_mac, DEFAULT_ETH_TYPE, args.size, sent)
                sock.send(frame)
                sent += 1
                print(f"[TX] seq={sent - 1} bytes={len(frame)}")
                if args.interval > 0:
                    time.sleep(args.interval)
        except KeyboardInterrupt:
            pass

    print(f"[INFO] Done. Total frames sent: {sent}")


if __name__ == "__main__":
    main()
