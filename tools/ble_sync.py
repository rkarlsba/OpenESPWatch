#!/usr/bin/env python3
import argparse, asyncio, struct, time
from bleak import BleakClient, BleakScanner

CTS_TIME = "00002a2b-0000-1000-8000-00805f9b34fb"

def cts_payload(now):
    weekday = now.tm_wday + 1 if now.tm_wday >= 0 else 7
    return struct.pack("<HBBBBBBBB", now.tm_year, now.tm_mon, now.tm_mday,
                       now.tm_hour, now.tm_min, now.tm_sec, weekday, 0, 1)

async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="OpenESPWatch")
    args = ap.parse_args()
    dev = None
    # macOS may cache an old GATT name, so check the advertised name too.
    found = await BleakScanner.discover(timeout=10.0, return_adv=True)
    for d, adv in found.values():
        want = args.name.lower()
        if want in (adv.local_name or "").lower() or want in (d.name or "").lower():
            dev = d
            break
    if not dev:
        print("not found")
        return
    print(f"connecting to {dev.address} ({dev.name}) ...")
    async with BleakClient(dev.address) as c:
        now = time.localtime()
        await c.write_gatt_char(CTS_TIME, cts_payload(now), response=True)
        print(f"wrote CTS {now.tm_year}-{now.tm_mon:02d}-{now.tm_mday:02d} {now.tm_hour:02d}:{now.tm_min:02d}:{now.tm_sec:02d}")

if __name__ == "__main__":
    asyncio.run(main())
