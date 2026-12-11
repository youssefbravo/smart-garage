"""Hardware-in-the-loop test for the smart garage.

Talks to the real board over USB serial, sends test commands, and checks the log lines it answers
with. Steps that need a hand (blocking the beam, tapping the tag) tell you what to do and wait.
The motor ONLY moves after you type "y".

    python tools/hil_test.py COM5            # all steps
    python tools/hil_test.py COM5 --auto     # only the steps that need no hand and no motor

Writes test-report.md next to this script and exits 1 if anything failed.
Needs: pip install pyserial (PlatformIO's Python already has it).
"""
import argparse
import datetime
import pathlib
import re
import sys
import time

import serial

STATUS_DOOR = re.compile(r"\[status\] door (\w+) \((.*?)\) \| beam (\d+) mV (\w+) \| outside\s+(\S+) cm (\w+) \| "
                         r"car\s+(\S+) cm (\w+) \| light (\w+) (\w+)")
STATUS_CHG = re.compile(r"\[status\] charging (\w+) .*\| battery (\d+)% .*?([\d.]+) V, (\d+) mA")


class Board:
    def __init__(self, port):
        self.s = serial.Serial()
        self.s.port, self.s.baudrate, self.s.timeout = port, 115200, 0.05
        self.s.dtr = self.s.rts = False  # opening the port must not reset the board
        self.s.open()
        self.log = []

    def reset(self):
        self.s.rts = True
        time.sleep(0.1)
        self.s.rts = False

    def read_for(self, seconds):
        end, buf = time.time() + seconds, b""
        while time.time() < end:
            buf += self.s.read(1024)
        lines = buf.decode(errors="replace").splitlines()
        self.log += lines
        return lines

    def wait_for(self, pattern, seconds):
        """Read until a line matches; return the match (or None after `seconds`)."""
        rx, end, pending = re.compile(pattern), time.time() + seconds, b""
        while time.time() < end:
            pending += self.s.read(1024)
            *done, pending = pending.split(b"\n")
            for raw in done:
                line = raw.decode(errors="replace").rstrip()
                self.log.append(line)
                m = rx.search(line)
                if m:
                    return m
        return None

    def send(self, cmd):
        self.s.reset_input_buffer()
        self.s.write(cmd.encode())

    def status(self):
        self.send("?")
        lines = self.read_for(0.8)
        door = chg = None
        for line in lines:
            door = door or STATUS_DOOR.search(line)
            chg = chg or STATUS_CHG.search(line)
        return door, chg


results = []


def check(name, ok, note=""):
    results.append((name, bool(ok), note))
    print(f"  {'PASS' if ok else 'FAIL'}  {name}" + (f"  ({note})" if note else ""))
    return ok


def ask(text):
    return input(f"\n>>> {text} ").strip().lower()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("--auto", action="store_true", help="skip steps that need a hand or the motor")
    args = ap.parse_args()
    b = Board(args.port)

    print("\n1. Boot")
    b.reset()
    boot = b.read_for(6)
    text = "\n".join(boot)
    check("boots and prints its banner", "=== smart garage ===" in text)
    m = re.search(r"\[boot\] last reset: (.+)", text)
    check("reset reason reported", m, m.group(1) if m else "")
    check("card reader answers", re.search(r"card reader version 0x(?!00|FF)", text), "")
    check("screen found", "[screen] ready" in text)
    check("web page up", "[web] page ready" in text)
    check("own Wi-Fi up", "[net] own Wi-Fi" in text)
    check("no watchdog reset during boot", "WATCHDOG" not in text)

    print("\n2. Bus and sensors")
    b.send("i")
    found = b.wait_for(r"\[i2c\] 100 kHz, found:(.*)", 3)
    check("I2C: screen at 0x3C", found and "0x3C" in found.group(1), found.group(1).strip() if found else "no answer")
    door, chg = b.status()
    check("status line readable", door and chg)
    if door:
        beam_mv = int(door.group(3))
        check("beam reading is sane (not stuck at full scale)", door.group(4) != "FAULT", f"{beam_mv} mV")
        check("outside sensor answers (not FAULT)", door.group(6) != "FAULT", f"{door.group(5)} cm")
        check("door position known", door.group(1) in ("OPEN", "CLOSED"), door.group(1))
    if chg:
        check("charging values estimated (12 V, 0 mA idle)",
              float(chg.group(3)) == 12.0 and (chg.group(1) == "CHARGING" or int(chg.group(4)) == 0),
              f"{chg.group(3)} V, {chg.group(4)} mA")

    print("\n3. Light commands")
    b.send("n")
    check("light ON command", b.wait_for(r"\[light\] mode ON", 2))
    door, _ = b.status()
    check("strip is on", door and door.group(10) == "ON")
    b.send("f")
    check("light OFF command", b.wait_for(r"\[light\] mode OFF", 2))
    door, _ = b.status()
    check("strip is off", door and door.group(10) == "off")
    b.send("a")
    check("back to AUTO", b.wait_for(r"\[light\] mode AUTO", 2))

    print("\n4. Charging stop command")
    b.send("x")
    time.sleep(0.5)
    _, chg = b.status()
    check("stop leaves the load off (0 mA)", chg and int(chg.group(4)) == 0)

    if not args.auto:
        print("\n5. Beam (hand)")
        b.send("n")  # strip on: the hard case
        if ask("Strip is ON. Put your hand in the beam and keep it there, then press Enter.") is not None:
            door, _ = b.status()
            check("beam BLOCKED with the strip on", door and door.group(4) == "BLOCKED",
                  f"{door.group(3)} mV" if door else "")
        if ask("Take your hand away, then press Enter.") is not None:
            time.sleep(0.3)
            door, _ = b.status()
            check("beam clear again", door and door.group(4) == "clear", f"{door.group(3)} mV" if door else "")
        b.send("a")

        print("\n6. Swing zone (hand)")
        if ask("Hold your hand about 15 cm in front of the OUTSIDE sensor, then press Enter.") is not None:
            door, _ = b.status()
            check("outside BLOCKED within 25 cm", door and door.group(6) == "BLOCKED", f"{door.group(5)} cm" if door else "")
        ask("Take your hand away, then press Enter.")

        print("\n7. Car and AUTO light")
        if ask("Put the model car in front of the INSIDE sensor, then press Enter.") is not None:
            ok = b.wait_for(r"\[car\] car PRESENT", 2) or (b.status()[0] or [None] * 9)[8] == "PRESENT"
            check("car detected", ok)
            door, _ = b.status()
            check("AUTO light on with the car", door and door.group(10) == "ON")

        print("\n8. Tag charging")
        if ask("Car in place: tap the KEY TAG once, then press Enter.") is not None:
            _, chg = b.status()
            check("charging started", chg and chg.group(1) == "CHARGING")
            check("estimated 255 mA while charging", chg and int(chg.group(4)) == 255, f"{chg.group(4)} mA" if chg else "")
        if ask("Tap the KEY TAG again (wait 2 s after the first tap), then press Enter.") is not None:
            _, chg = b.status()
            check("second tap stops and resets", chg and chg.group(1) == "IDLE" and chg.group(2) == "0")
        if ask("Tap the WHITE CARD, then press Enter.") is not None:
            check("white card refused", any("REFUSED" in l for l in b.log[-40:]))

        print("\n9. Door (motor)")
        if ask("Door area clear and 12 V in? Type y to let the door move.") == "y":
            door, _ = b.status()
            first = "c" if door and door.group(1) == "OPEN" else "o"
            for cmd in (first, "c" if first == "o" else "o"):
                want = "OPEN" if cmd == "o" else "CLOSED"
                b.send(cmd)
                m = b.wait_for(rf"-> {want} \(OK\)|REFUSED", 5)
                t = re.findall(r"travel time (\d+) ms", "\n".join(b.log[-10:]))
                check(f"door reaches {want}", m and want in m.group(0), f"{t[-1]} ms" if t else "")
            if ask("Door is CLOSED? Hold your hand in front of the OUTSIDE sensor, then press Enter.") is not None:
                b.send("o")
                check("door refuses to open with something outside",
                      b.wait_for(r"REFUSED to move: Outside blocked", 2))
        else:
            print("  (door steps skipped)")

    b.read_for(0.5)
    write_report(args.port, b.log)
    failed = [r for r in results if not r[1]]
    print(f"\n{len(results) - len(failed)} of {len(results)} checks passed.")
    sys.exit(1 if failed else 0)


def write_report(port, log):
    out = pathlib.Path(__file__).with_name("test-report.md")
    rows = "\n".join(f"| {n} | {'PASS' if ok else '**FAIL**'} | {note} |" for n, ok, note in results)
    out.write_text(f"# Hardware test report\n\n{datetime.datetime.now():%Y-%m-%d %H:%M}, board on {port}\n\n"
                   f"| Check | Result | Notes |\n|---|---|---|\n{rows}\n\n<details><summary>Serial log</summary>\n\n"
                   "```\n" + "\n".join(log[-400:]) + "\n```\n</details>\n", encoding="utf-8")
    print(f"\nReport: {out}")


if __name__ == "__main__":
    main()
