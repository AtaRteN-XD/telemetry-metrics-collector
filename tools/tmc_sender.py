#!/usr/bin/env python3
"""Тестовый отправитель телеметрии для tmc (Windows/Linux, stdlib).

Имитирует поток пакетов с опциональными потерями и дубликатами —
позволяет проверить учёт потерь end-to-end без реального железа.

Пример:
  python tools/tmc_sender.py --port 5005 --count 200 --interval-ms 50 \
      --drop-every 10 --dup-every 25
"""
import argparse
import socket
import struct
import time

MAGIC = 0x544D4331
HEADER = struct.Struct("<IHIQI")


def build(seq: int, node: int, ts_us: int, payload: bytes) -> bytes:
    return HEADER.pack(MAGIC, node, seq, ts_us, len(payload)) + payload


def main() -> None:
    ap = argparse.ArgumentParser(description="TMC test sender")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=5005)
    ap.add_argument("--count", type=int, default=100)
    ap.add_argument("--interval-ms", type=float, default=50.0)
    ap.add_argument("--node-id", type=int, default=7)
    ap.add_argument("--drop-every", type=int, default=0,
                    help="каждый N-й пакет не отправлять (0 = без потерь)")
    ap.add_argument("--dup-every", type=int, default=0,
                    help="каждый N-й пакет отправлять дважды (0 = без дубликатов)")
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sent = dropped = duped = 0
    t0 = time.time_ns() // 1000
    for seq in range(args.count):
        if args.drop_every and (seq + 1) % args.drop_every == 0:
            dropped += 1
            continue
        pkt = build(seq, args.node_id, t0 + seq * 1000, b"TMCTEST")
        sock.sendto(pkt, (args.host, args.port))
        sent += 1
        if args.dup_every and (seq + 1) % args.dup_every == 0:
            sock.sendto(pkt, (args.host, args.port))
            duped += 1
        time.sleep(args.interval_ms / 1000.0)
    sock.close()
    print(f"отправлено {sent}, пропущено {dropped}, дубликатов {duped}")


if __name__ == "__main__":
    main()
