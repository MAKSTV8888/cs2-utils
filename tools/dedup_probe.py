#!/usr/bin/env python3
"""
dedup_probe.py — ответ на вопрос «можно ли дедупить .i64 и сколько это даст».

Меряет три вещи на 2+ файлах:
  1. Постраничное совпадение (выровненные блоки 4K) — понять, сжат .i64
     постранично или целиком. Если совпадение низкое, дедуп по сжатому файлу
     невозможен, и надо хранить базу без сжатия.
  2. Content-defined chunking (gear hash) — сколько уникальных чанков
     остаётся на N файлов и какой реальный коэффициент дедупа.
  3. Оценку на 100 билдов, исходя из измеренного среднего прироста.

Зависимостей нет, только стандартная библиотека. Работает и на Windows.

Запуск:
    python dedup_probe.py a.i64 b.i64 c.i64
    python dedup_probe.py *.i64 --chunk 65536 --min 16384
"""

from __future__ import annotations

import argparse
import hashlib
import os
import sys
import time

# ---------------------------------------------------------------- gear hash
# Таблица должна быть одинаковой между запусками: фиксируем seed.
_SEED = 0x6373327574696C73  # b"cs2utils"


def _gear_table() -> list[int]:
    state = _SEED
    table = []
    for _ in range(256):
        # xorshift64*, без внешних зависимостей
        state ^= (state << 13) & 0xFFFFFFFFFFFFFFFF
        state ^= state >> 7
        state ^= (state << 17) & 0xFFFFFFFFFFFFFFFF
        table.append(state)
    return table


GEAR = _gear_table()


def chunk_hashes_1pass(path: str, avg_size: int, min_size: int, max_size: int):
    """То же, но без повторного открытия: читаем кусками и режем на месте."""
    bits = avg_size.bit_length() - 1
    mask = (1 << bits) - 1
    out = []
    with open(path, "rb") as f:
        hasher = hashlib.blake2b(digest_size=16)
        chunk_len = 0
        h = 0
        while True:
            block = f.read(1 << 20)
            if not block:
                if chunk_len:
                    out.append((hasher.digest(), chunk_len))
                break
            i = 0
            n = len(block)
            while i < n:
                b = block[i]
                hasher.update(bytes((b,)))
                chunk_len += 1
                i += 1
                if chunk_len < min_size:
                    continue
                if chunk_len >= max_size:
                    out.append((hasher.digest(), chunk_len))
                    hasher = hashlib.blake2b(digest_size=16)
                    chunk_len = 0
                    h = 0
                    continue
                h = ((h << 1) + GEAR[b]) & 0xFFFFFFFFFFFFFFFF
                if (h & mask) == 0:
                    out.append((hasher.digest(), chunk_len))
                    hasher = hashlib.blake2b(digest_size=16)
                    chunk_len = 0
                    h = 0
    return out


def aligned_match_ratio(a: str, b: str, block: int = 4096) -> tuple[int, int]:
    """Сколько выровненных блоков совпадает у двух файлов."""
    same = total = 0
    with open(a, "rb") as fa, open(b, "rb") as fb:
        while True:
            ba = fa.read(block)
            bb = fb.read(block)
            if not ba and not bb:
                break
            total += 1
            if ba == bb:
                same += 1
    return same, total


def human(n: float) -> str:
    for unit in ("Б", "КБ", "МБ", "ГБ", "ТБ"):
        if abs(n) < 1024 or unit == "ТБ":
            return f"{n:.1f} {unit}"
        n /= 1024
    return f"{n:.1f} ТБ"


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("files", nargs="+")
    p.add_argument("--chunk", type=int, default=1 << 16, help="средний размер чанка (по умолчанию 64 КБ)")
    p.add_argument("--min", type=int, default=1 << 14, help="минимальный чанк (по умолчанию 16 КБ)")
    p.add_argument("--max", type=int, default=1 << 20, help="максимальный чанк (по умолчанию 1 МБ)")
    p.add_argument("--target-builds", type=int, default=100, help="на сколько билдов экстраполировать")
    p.add_argument("--skip-pages", action="store_true", help="не считать постраничное совпадение")
    args = p.parse_args()

    for f in args.files:
        if not os.path.isfile(f):
            print(f"нет файла: {f}", file=sys.stderr)
            return 2
    if len(args.files) < 2:
        print("нужно минимум 2 файла", file=sys.stderr)
        return 2

    print(f"файлов: {len(args.files)}")
    for f in args.files:
        print(f"  {os.path.basename(f):<40} {human(os.path.getsize(f)):>10}")

    # ---- 1. постраничное совпадение
    if not args.skip_pages:
        print("\n[1] выровненные блоки 4 КБ: сколько одинаковых у соседних файлов")
        for a, b in zip(args.files, args.files[1:]):
            same, total = aligned_match_ratio(a, b)
            pct = 100.0 * same / max(total, 1)
            print(f"  {os.path.basename(a)} <-> {os.path.basename(b)}: {pct:5.1f}%  ({same}/{total})")
            if pct > 60:
                print("      -> база сжата постранично, дедуп по .i64 реально работает")
            elif pct < 10:
                print("      -> похоже, сжато целиком; дедуп по сжатому файлу не даст ничего")

    # ---- 2. content-defined chunking
    print(f"\n[2] content-defined chunking: avg={human(args.chunk)}, min={human(args.min)}, max={human(args.max)}")
    seen: dict[bytes, int] = {}
    per_file = []
    total_raw = 0
    t0 = time.time()
    for f in args.files:
        chunks = chunk_hashes_1pass(f, args.chunk, args.min, args.max)
        size = os.path.getsize(f)
        total_raw += size
        new_bytes = 0
        for dg, ln in chunks:
            if dg not in seen:
                seen[dg] = ln
                new_bytes += ln
        per_file.append((f, size, len(chunks), new_bytes))
        print(f"  {os.path.basename(f):<40} чанков={len(chunks):>7}  новых={human(new_bytes):>10}")
    dt = time.time() - t0
    store = sum(seen.values())

    print(f"\n  уникальных чанков: {len(seen)}")
    print(f"  хранилище:        {human(store)}")
    print(f"  исходный объём:   {human(total_raw)}")
    print(f"  коэффициент дедупа: {total_raw / max(store, 1):.1f}x")
    print(f"  (посчитано за {dt:.1f} с)")

    # ---- 3. экстраполяция
    n = len(args.files)
    delta = [x[3] for x in per_file[1:]]
    if delta:
        avg_delta = sum(delta) / len(delta)
        base = per_file[0][1]
        est = base + avg_delta * (args.target_builds - 1)
        print(f"\n[3] на {args.target_builds} билдов при среднем приросте {human(avg_delta)}/билд:")
        print(f"  без дедупа: {human(base * args.target_builds)}")
        print(f"  с дедупом:  {human(est)}")
        if est <= 50 * 1024**3:
            print("  -> влезает в лимит 50 ГБ")
        else:
            print("  -> НЕ влезает в 50 ГБ, нужен больший средний чанк или другой подход")

    return 0


if __name__ == "__main__":
    sys.exit(main())
