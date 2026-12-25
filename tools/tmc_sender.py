#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""tmc_sender.py — тестовый отправитель телеметрии TMC.

Заменяет прошивку ESP32 при отладке приёмника: шлёт пакеты протокола TMC
по UDP и/или через последовательный порт (SLIP-кадрирование), умеет
имитировать потери и дубликаты, печатает ожидаемые счётчики для сверки
со сводкой tmc.

Примеры (Windows):

    # только UDP
    python tools\tmc_sender.py --port 5005 --count 200 --interval-ms 50 --drop-every 10 --dup-every 25

    # только serial (COM3)
    python tools\tmc_sender.py --serial COM3 --baud 115200 --count 500 --interval-ms 20

    # оба канала одновременно — как реальная схема «serial: данные, UDP: логи»
    python tools\tmc_sender.py --port 5005 --serial COM3 --baud 115200 --count 300

    # самопроверка кадрирования и формата пакета (без портов)
    python tools\tmc_sender.py --selftest

Зависимости: pyserial — только для режима --serial (pip install pyserial).
"""

import argparse
import socket
import struct
import sys
import time

# --- Протокол TMC (см. docs/protocol.md) ---------------------------------

MAGIC = 0x544D4331  # «TMC1», little-endian в проводе

# magic:u32  node_id:u16  seq:u32  timestamp_us:u64  payload_len:u32
HEADER = struct.Struct("<IHIQI")
assert HEADER.size == 22


def build_packet(node_id: int, seq: int, payload: bytes) -> bytes:
    ts_us = time.time_ns() // 1000
    return HEADER.pack(MAGIC, node_id, seq, ts_us, len(payload)) + payload


# --- SLIP (RFC 1055) — кадрирование serial-потока -------------------------

SLIP_END, SLIP_ESC, SLIP_ESC_END, SLIP_ESC_ESC = 0xC0, 0xDB, 0xDC, 0xDD


def slip_encode(data: bytes) -> bytes:
    out = bytearray((SLIP_END,))
    for b in data:
        if b == SLIP_END:
            out += bytes((SLIP_ESC, SLIP_ESC_END))
        elif b == SLIP_ESC:
            out += bytes((SLIP_ESC, SLIP_ESC_ESC))
        else:
            out.append(b)
    out.append(SLIP_END)
    return bytes(out)


def slip_decode(stream: bytes):
    """Разбор потока на кадры (для самопроверки энкодера)."""
    frames, cur, esc = [], bytearray(), False
    for b in stream:
        if b == SLIP_END:
            if cur or esc:
                frames.append(bytes(cur))
            cur, esc = bytearray(), False
        elif esc:
            if b == SLIP_ESC_END:
                cur.append(SLIP_END)
            elif b == SLIP_ESC_ESC:
                cur.append(SLIP_ESC)
            else:
                cur.clear()  # ошибка кадрирования — кадр отброшен
            esc = False
        elif b == SLIP_ESC:
            esc = True
        else:
            cur.append(b)
    return frames


# --- Каналы отправки -------------------------------------------------------

class Channel:
    name = "?"
    sent = 0            # уникальных пакетов ушло в канал
    dups = 0            # повторных отправок
    dropped = 0         # пакетов, намеренно не отправленных (имитация потерь)
    errors = 0

    def expect_summary(self):
        return (self.sent, self.dropped, self.dups)

    def line(self):
        recv, lost, dups = self.expect_summary()
        total = recv + lost
        pct = 100.0 * lost / total if total else 0.0
        return (f"{self.name}: отправлено {self.sent}, пропущено {self.dropped}, "
                f"дубликатов {self.dups}, ошибок {self.errors} -> "
                f"ожидается recv={recv} lost={lost} loss%={pct:.2f} dups={dups}")


class UdpChannel(Channel):
    name = "udp"

    def __init__(self, host, port):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addr = (host, port)

    def send(self, pkt):
        self.sock.sendto(pkt, self.addr)

    def close(self):
        self.sock.close()


class SerialChannel(Channel):
    name = "serial"

    def __init__(self, port, baud):
        try:
            import serial  # pyserial
        except ImportError:
            raise SystemExit(
                "serial: нужен пакет pyserial -> pip install pyserial")
        self.ser = serial.Serial(port=port, baudrate=baud,
                                 bytesize=8, parity="N", stopbits=1,
                                 timeout=0, write_timeout=2.0)

    def send(self, pkt):
        self.ser.write(slip_encode(pkt))

    def close(self):
        self.ser.close()


# --- Основной цикл ---------------------------------------------------------

def send_loop(channels, args):
    payload = bytes(range(256)) * ((args.payload_bytes + 255) // 256)
    payload = payload[:args.payload_bytes]

    for ch in channels:
        print(f"[{ch.name}] канал открыт")

    interval = args.interval_ms / 1000.0
    next_t = time.monotonic()
    stats = {id(ch): ch for ch in channels}

    try:
        for i in range(args.count):
            seq = args.seq_start + i
            pkt = build_packet(args.node_id, seq, payload)

            dropped = bool(args.drop_every and (i + 1) % args.drop_every == 0)
            n_dups = 1 if (args.dup_every and (i + 1) % args.dup_every == 0) else 0

            for ch in channels:
                if dropped:
                    ch.dropped += 1
                    continue
                ch.send(pkt)
                ch.sent += 1
                for _ in range(n_dups):
                    ch.send(pkt)
                    ch.dups += 1

            if (i + 1) % 50 == 0 or i + 1 == args.count:
                print(f"  пакет {i + 1}/{args.count} (seq {seq})")

            # равномерный темп без накопления сдвига фазы
            next_t += interval
            pause = next_t - time.monotonic()
            if pause > 0:
                time.sleep(pause)
    except KeyboardInterrupt:
        print("\nпрервано пользователем (частичная сводка ниже)")
    except OSError as e:
        for ch in channels:
            ch.errors += 1
        print(f"\nошибка отправки: {e}", file=sys.stderr)
    finally:
        print("\n--- Сводка отправителя ---")
        for ch in channels:
            print(ch.line())
            ch.close()


def check_throughput(args):
    """Предупреждение, если serial не успевает за темпом."""
    if not args.serial:
        return
    frame = args.payload_bytes + HEADER.size + 2  # ~2 байта на END
    rate_bps = frame * 1000.0 / args.interval_ms * (1.25 if args.dup_every else 1.0)
    limit = args.baud / 10.0  # 8N1 = 10 бит на байт
    if rate_bps > limit * 0.9:
        print(f"ПРЕДУПРЕЖДЕНИЕ: serial @ {args.baud} бод не потянет "
              f"{rate_bps:.0f} байт/с (лимит ~{limit:.0f}). "
              f"Уменьшите payload или увеличьте interval-ms.", file=sys.stderr)


def selftest():
    ok = True

    # 1) заголовок: размер и magic
    pkt = build_packet(7, 42, b"ABC")
    m, node, seq, ts, plen = HEADER.unpack(pkt[:HEADER.size])
    if not (m == MAGIC and node == 7 and seq == 42 and plen == 3
            and pkt[HEADER.size:] == b"ABC"):
        print("FAIL: структура пакета"); ok = False

    # 2) SLIP: полный цикл кодирование/декодирование
    # (пустой кадр между двумя END — это просто граница, кадров не появляется)
    for sample in (b"\xC0", b"\xDB", b"\xC0\xDBhello\xC0\xDB",
                   bytes(range(256))):
        if slip_decode(slip_encode(sample)) != [sample]:
            print(f"FAIL: SLIP roundtrip {sample[:8]!r}..."); ok = False
    if slip_decode(slip_encode(b"")) != []:
        print("FAIL: пустой кадр не должен порождать данные"); ok = False

    # 3) склейка двух кадров в один поток
    a, b = b"first\xC0packet", b"second"
    stream = slip_encode(a) + slip_encode(b)
    if slip_decode(stream) != [a, b]:
        print("FAIL: два кадра подряд"); ok = False

    # 4) разрыв потока посреди эскейп-байта: потерян байт после 0xDB —
    # кадр обязан быть отброшен, а не восстановлен как мусор
    enc = slip_encode(b"\xDB\xDC")
    cut = enc[:-3] + bytes([enc[-1]])
    if slip_decode(cut) == [b"\xDB\xDC"]:
        print("FAIL: обрезанный эскейп должен отбрасывать кадр"); ok = False

    print("SELFTEST: OK" if ok else "SELFTEST: ЕСТЬ ОШИБКИ")
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description="Тестовый отправитель TMC (UDP и/или serial)")
    ap.add_argument("--udp", default="127.0.0.1", help="хост приёмника (по умолчанию 127.0.0.1)")
    ap.add_argument("--port", type=int, help="UDP-порт приёмника (для tmc: --port 5005)")
    ap.add_argument("--serial", help="COM-порт, например COM3")
    ap.add_argument("--baud", type=int, default=115200, help="скорость serial (по умолчанию 115200)")
    ap.add_argument("--count", type=int, default=100, help="сколько пакетов отправить")
    ap.add_argument("--interval-ms", type=float, default=100.0, help="пауза между пакетами, мс")
    ap.add_argument("--payload-bytes", type=int, default=64, help="размер полезной нагрузки")
    ap.add_argument("--node-id", type=int, default=1, help="идентификатор узла")
    ap.add_argument("--seq-start", type=int, default=0, help="начальный seq")
    ap.add_argument("--drop-every", type=int, metavar="N", help="каждый N-й пакет НЕ отправлять (имитация потерь)")
    ap.add_argument("--dup-every", type=int, metavar="N", help="каждый N-й пакет отправлять дважды (имитация дубликатов)")
    ap.add_argument("--selftest", action="store_true", help="проверка кодека без портов и выход")
    args = ap.parse_args()

    if args.selftest:
        sys.exit(selftest())

    if not args.port and not args.serial:
        ap.error("укажите хотя бы один канал: --port N (UDP) или --serial COMx")

    channels = []
    if args.port:
        channels.append(UdpChannel(args.udp, args.port))
    if args.serial:
        check_throughput(args)
        channels.append(SerialChannel(args.serial, args.baud))

    send_loop(channels, args)


if __name__ == "__main__":
    main()
