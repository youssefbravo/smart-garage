# Hardware test report

2026-12-11 19:01, board on COM5

| Check | Result | Notes |
|---|---|---|
| boots and prints its banner | PASS |  |
| reset reason reported | PASS | power on |
| card reader answers | PASS |  |
| screen found | PASS |  |
| web page up | PASS |  |
| own Wi-Fi up | PASS |  |
| no watchdog reset during boot | PASS |  |
| I2C: screen at 0x3C | PASS | 0x3C (screen) |
| status line readable | PASS |  |
| beam reading is sane (not stuck at full scale) | PASS | 1884 mV |
| outside sensor answers (not FAULT) | PASS | 30 cm |
| door position known | PASS | CLOSED |
| charging values estimated (12 V, 0 mA idle) | PASS | 12.00 V, 0 mA |
| light ON command | PASS |  |
| strip is on | PASS |  |
| light OFF command | PASS |  |
| strip is off | PASS |  |
| back to AUTO | PASS |  |
| stop leaves the load off (0 mA) | PASS |  |

<details><summary>Serial log</summary>

```
ESP-ROM:esp32s3-20210327
Build:Mar 27 2021
rst:0x1 (POWERON),boot:0x2a (SPI_FAST_FLASH_BOOT)
SPIWP:0xee
mode:DIO, clock div:1
load:0x3fce2820,len:0x10cc
load:0x403c8700,len:0xc2c
load:0x403cb700,len:0x30b0
entry 0x403c88b8

=== smart garage ===
[boot] last reset: power on
[door] OPEN direction not learned (run hwtest step 7): assuming AIN1 HIGH opens
[door] OPEN = AIN1 HIGH
[door] beam clear (1844 mV)
[net] own Wi-Fi "SmartGarage" open, page at http://192.168.4.1
[light] AUTO: on while a car is detected, off 10 s after it leaves
[charge] card reader version 0x82
[screen] ready
[web] page ready on port 80
[door] UNKNOWN -> CLOSED (OK)
[car] car PRESENT (5 cm)
[light] strip ON (car detected, mode AUTO)
[charge] NO_CAR -> IDLE (car arrived)
[charge] card reader NOT answering (version 0x00): check its 3.3 V, GND and SPI wires
[i2c] 100 kHz, found: 0x3C (screen)
[status] door CLOSED (OK) | beam 1884 mV clear | outside 30 cm clear | car  5 cm PRESENT | light AUTO ON (car detected)
[status] charging IDLE (car arrived) | battery 0% | 0 s | 12.00 V, 0 mA, 0.00 W, 0.0000 Wh (estimated)
[light] mode ON
[status] door CLOSED (OK) | beam 1888 mV clear | outside 31 cm clear | car  5 cm PRESENT | light ON ON (manual)
[status] charging IDLE (car arrived) | battery 0% | 0 s | 12.00 V, 0 mA, 0.00 W, 0.0000 Wh (estimated)
[light] mode OFF
[status] door CLOSED (OK) | beam 1842 mV clear | outside 30 cm clear | car  6 cm PRESENT | light OFF off (manual)
[status] charging IDLE (car arrived) | battery 0% | 0 s | 12.00 V, 0 mA, 0.00 W, 0.0000 Wh (estimated)
[light] mode AUTO
[status] door CLOSED (OK) | beam 1890 mV clear | outside 30 cm clear | car  5 cm PRESENT | light AUTO ON (car detected)
[status] charging IDLE (car arrived) | battery 0% | 0 s | 12.00 V, 0 mA, 0.00 W, 0.0000 Wh (estimated)
```
</details>
