import argparse
import shutil
import socket
import struct
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_ETHERTYPE = 0x88B5  # Local Experimental ETH
IPV4_ETHERTYPE = 0x0800
GARBAGE_ETHERTYPE = 0x9999

SOL_PACKET = 263
PACKET_QDISC_BYPASS = 20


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


def disable_tx_offloading(iface: str) -> None:
    if shutil.which("ethtool") is None:
        print("[WARN] ethtool is not installed; skipping offloading disable.", file=sys.stderr)
        return

    result = subprocess.run(
        ["ethtool", "-K", iface, "tx", "off", "tso", "off", "gso", "off"],
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode != 0:
        msg = result.stderr.strip() or result.stdout.strip()
        print(f"[WARN] Could not disable all TX offloads on {iface}: {msg}", file=sys.stderr)


def build_frame(dst_mac: bytes, src_mac: bytes, mode: str, payload_size: int, seq: int) -> bytes:
    seq_bytes = struct.pack("!I", seq)

    if mode == "normal":
        header = struct.pack("!6s6sH", dst_mac, src_mac, DEFAULT_ETHERTYPE)
        pad_len = max(0, payload_size - len(seq_bytes))
        payload = seq_bytes + (b"\xaa" * pad_len)
        return header + payload

    if mode == "bad-ip":
        header = struct.pack("!6s6sH", dst_mac, src_mac, IPV4_ETHERTYPE)
        bad_ipv4 = struct.pack(
            "!BBHHHBBH4s4s",
            0x4F,
            0x00,
            0xFFFF,
            seq & 0xFFFF,
            0x0000,
            64,
            6,
            0xDEAD,
            b"\xc0\xa8\x01\x01",
            b"\xc0\xa8\x01\x02",
        )
        return header + bad_ipv4 + seq_bytes

    if mode == "eth-min":
        header = struct.pack("!6s6sH", dst_mac, src_mac, DEFAULT_ETHERTYPE)
        return header + seq_bytes

    if mode == "garbage":
        header = struct.pack("!6s6sH", dst_mac, src_mac, GARBAGE_ETHERTYPE)
        pad_len = max(0, payload_size - len(seq_bytes))
        pattern = (b"\x00\xff" * ((pad_len // 2) + 1))[:pad_len]
        return header + seq_bytes + pattern

    if mode == "oversized":
        header = struct.pack("!6s6sH", dst_mac, src_mac, DEFAULT_ETHERTYPE)
        pad_len = max(0, 1600 - len(seq_bytes))
        return header + seq_bytes + (b"\xbb" * pad_len)

    raise ValueError(f"Unsupported mode: {mode}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Ethernet Packet Generator")
    parser.add_argument("--iface", default="veth0", help="Network interface (default = veth0)")
    parser.add_argument(
        "--dst_mac",
        default="ff:ff:ff:ff:ff:ff",
        help="Destination MAC (default: broadcast ff:ff:ff:ff:ff:ff)",
    )
    parser.add_argument(
        "--mode",
        choices=["normal", "bad-ip", "eth-min", "garbage", "oversized"],
        default="normal",
        help="Frame generation mode (default: normal)",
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

    disable_tx_offloading(args.iface)

    try:
        sock = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)
        sock.bind((args.iface, 0))
    except PermissionError:
        print("[ERROR] Raw sockets require root. Run with sudo.", file=sys.stderr)
        sys.exit(1)

    try:
        sock.setsockopt(SOL_PACKET, PACKET_QDISC_BYPASS, 1)
    except OSError:
        print("[WARN] PACKET_QDISC_BYPASS not supported on this interface.", file=sys.stderr)

    print(f"[INFO] Sending raw frames on {args.iface} -> {args.dst_mac} (Press Ctrl + C to end.)")
    sent = 0

    with sock:
        try:
            while args.count == 0 or sent < args.count:
                frame = build_frame(dst_mac, src_mac, args.mode, args.size, sent)
                sock.send(frame)
                sent += 1
                print(f"[TX] seq={sent - 1} bytes={len(frame)}")
                if args.interval > 0:
                    time.sleep(args.interval)
        except OSError as e:
            print(f"[ERROR] Transmit failed: {e}", file=sys.stderr)
            if e.errno == 90:
                print(
                    f"Frame exceeds MTU. Run: sudo ip link set {args.iface} mtu 2000",
                    file=sys.stderr,
                )
            sys.exit(1)
        except KeyboardInterrupt:
            pass

    print(f"[INFO] Done. Total frames sent: {sent}")


if __name__ == "__main__":
    main()
