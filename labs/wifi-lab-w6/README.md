# W6 Appliance switch

Track: **Wi-Fi** · part of the [esp-labs](../../README.md) monorepo.

## `wifi-lab-w6`

W6 Appliance switch: one ESP32-S3 drives two opto-isolated relay modules, so a phone on your
Wi-Fi can switch a ventilation fan and an electrostatic pre-filter as one unit — in the order
that keeps the dust path safe. The phone page shows both appliances live; the board keeps the
timing even if the phone disappears.

> **Full scheme (single entry point):**
> [`Slayer-Falcon/Test` → `esp32-air-control/docs/00-方案总览.md`](https://github.com/Slayer-Falcon/Test/blob/main/esp32-air-control/docs/00-方案总览.md)
> — architecture, BOM, wiring, timing, safety, validation steps and build commands in one document.
> The authoritative source lives there; this lab is the same firmware registered in the course.

```sh
uv run pio run -d labs/wifi-lab-w6 -e wifi-lab-w6                       # compile
uv run pio run -d labs/wifi-lab-w6 -e wifi-lab-w6 -t upload -t monitor  # flash + watch
```

> On the Windows machine the official `espressif32` platform is already cached, so the build needs
> no download. Switch the `platform` line in `platformio.ini` to the commented pioarduino URL to
> match the rest of the repo on macOS.

## What it does

- **One switch for two appliances** — a phone page with a single button, live state for both.
- **Safe order, both ways.** Start: the pre-filter comes on first, waits 3 s for the high voltage
  to build, then the fan starts. Stop: the fan stops first, the pre-filter keeps running 10 s to
  pull the remaining dust through, then the high voltage is cut.
- **Physical stop** — short-press the BOOT button, or hit "stop everything" on the page.
- **Set-up over a hotspot** — the board opens `AirControl-xxxx` (password `air12345`), you pick a
  network in the page, and it remembers it across power cycles.
- **Reachable on the LAN** — `http://aircontrol.local`, or the IP it prints on the serial port.
- **Fails safe** — the relays never energise on power-up, and if the program stops for 30 s the
  board cuts both outputs.

## Wiring

> ⚠️ One of the two appliances runs on mains. Read the safety notes at the bottom before you wire
> anything, and do every mains-side connection **with the power off**.

**Full diagram:** [`docs/wiring.svg`](docs/wiring.svg) — the low-voltage side and the mains side
drawn separately, with the opto-isolation gap marked.
**Risk assessment and the protection hardware to buy:** [`docs/06-risk-and-protection.md`](docs/06-risk-and-protection.md).

```
ESP32-S3 (N16R8)                 Relay module 1 (5 V, opto-isolated)   Relay module 2 (5 V, opto-isolated)
─────────────────────            ────────────────────────────────    ────────────────────────────────
GPIO 12  ────────────────────▶ IN1      ┌───────────┐             ┌───────────┐
GND      ────────────────────▶ GND      │  relay 1  │             │  relay 2  │
3V3      ────────────────────▶ VCC      │  (ion)    │             │  (fan)    │
                                  └────┬──────┴──────┘             └───────┬──────┴───────┘
                                       │                                │
                              COM/NO ──┴──▶ 220 V side             COM/NO ──┴──▶ 220 V side
                                            (pre-filter)                  (fan)
```

| ESP32-S3 | → | Where it goes | Note |
|---|---|---|---|
| GPIO 12 | → | relay 1 `IN` | high-voltage electrostatic pre-filter |
| GPIO 13 | → | relay 2 `IN` | ventilation fan |
| GPIO 0 | ← | on-board BOOT button | short press = stop everything |
| GPIO 48 | → | on-board status LED | solid = running, blinking = switching |
| 3V3 | → | relay `VCC` | or a separate 5 V supply, as long as GND is shared |
| GND | → | relay `GND` | **must be common with the ESP32 GND** |

Relay side, per channel: the mains device goes across `COM` and `NO`. `NO` (normally open) means the
contact is open until the ESP32 asks for power — the same "off by default" rule as the board itself.

### Protection the board cannot do for you

The firmware fails safe (off on power-up, cuts both outputs if it stalls). The **mains** side needs
hardware of its own — the full reasoning and the shopping list are in
[`docs/06-risk-and-protection.md`](docs/06-risk-and-protection.md). The short version:

- **Must have:** an RCBO (or MCB + RCD) at the mains inlet, a lockable 2-pole isolator switch, and a
  fuse per appliance branch. The isolator is the only way to stop a welded relay contact.
- **Must have:** an RC snubber (0.1 µF / 400 V + 100 Ω) across each `COM`–`NO` pair — it kills the
  arc and the contact noise. Do **not** put a bare capacitor across the contact.
- **Must have:** a **separate 5 V supply (≥ 1 A)** for the two relay coils; the ESP32's 3V3 rail
  cannot carry them, and a brown-out there resets the board with its outputs in an unknown state.
- **Should have:** a MOV (14D431K / 14D471K) across each contact, a 470 µF + 0.1 µF bulk/decoupling
  pair at the 5 V rail, a 1 kΩ series resistor and an ESD TVS on each GPIO, and an **isolated USB**
  adapter when the board is plugged into a mains-powered setup.
- **Should have:** a ZMPT101B voltage sensor, so the board refuses to start on under-voltage and
  cuts both outputs on over-voltage.

## The sequence in the log

Start:

```
[指令] 开机：先启动静电前置器
[继电器] 静电前置器 接通
[时序] 静电就绪 → 启动新风机        ← 3 s later
[继电器] 新风机 接通
[时序] 进入正常运行状态               ← 2 s later
```

Stop:

```
[指令] 关机：先停风机，静电继续工作排空粉尘
[继电器] 新风机 断开
[时序] 排空完成 → 断开静电高压        ← 10 s later
[继电器] 静电前置器 断开
[时序] 已全部关闭                      ← 2 s later (voltage bleed)
```

## Serial commands

Plug the board in over USB and type these in the monitor:

| Command | Effect |
|---|---|
| `on` | start in the safe order (filter, then fan) |
| `off` | stop in the safe order (fan, then filter, 10 s) |
| `stop` | cut both outputs at once |
| `status` | print the state as JSON |
| `wifi` | print the SSID, IP and signal strength |
| `help` | list the commands |

## Tuning

Everything lives in `src/config.h`:

| Constant | Meaning | Default |
|---|---|---|
| `PIN_RELAY_ION` | relay 1 (pre-filter) | 12 |
| `PIN_RELAY_FAN` | relay 2 (fan) | 13 |
| `RELAY_ACTIVE_LOW` | relay module energises on a low input | `true` |
| `ION_WARMUP_MS` | wait for the high voltage before the fan | 3000 |
| `FAN_SPINDOWN_MS` | keep filtering after the fan stops | 10000 |
| `SAFETY_TIMEOUT_MS` | cut both outputs if the program stalls | 30000 |

## ⚠️ Safety

- Do every mains-side connection with the **power off**, and check with a meter before you touch it.
- The relay modules must be **opto-isolated**. The coil side (low voltage) touches the ESP32 and
  GND only; the contact side (mains) is the only part that touches mains. **Never join the two grounds.**
- Put the mains side in an **insulated enclosure**.
- The house must have an **RCD / residual-current breaker**, and someone must test it.
- Before the first power-on, measure between the **ESP32's GND and the mains live wire**: it must
  read more than 1 MΩ. Anything less means stop.
- The electrostatic pre-filter makes ozone while it runs. Give it a carbon filter, and do not run it
  for hours in a closed small room.
- If you are not sure, get an electrician. A wrong wire here burns the board or shocks somebody.
