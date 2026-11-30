# MIDI Commander CFW

An **output-only** custom firmware and configurator for the **MeloAudio MIDI Commander** foot controller
(sold in Europe as the **Harley Benton MP-100**), with the pedal's **NiMH battery charging** brought back.

It is a fork of [Charles5150/midi-commander-custom](https://github.com/Charles5150/midi-commander-custom)
(itself built on [arasan95](https://github.com/arasan95/midi-commander-custom) and the original project by
[harvie256](https://github.com/harvie256/midi-commander-custom)). Everything good in it comes from their work:
see [Credits](#credits).

**→ [Open the web configurator](https://geppo1988.github.io/midi-commander-cfw/)** (Chrome / Edge / Opera on a
computer): edit, read and write the pedal, update its firmware, or try it with a simulated pedal.

---

## What is different in this fork

### 1. It only drives — on purpose
The pedal **sends MIDI to control your gear** (presets, effects on/off, tuner, tap, looper, …). The two-way device
modules of the upstream firmware, which *listened* to a Kemper Profiler or a Boss GT-1000 (rig / patch names on the
display, LEDs following the device), are **compiled out** (`-DMC_NO_KEMPER`, `-DMC_NO_GT1000`):

- the flash was full (a few hundred bytes left): removing them frees about **2–3 kB for new features**;
- most floor units (Sonicake Pocket Master / Smart Box, Hotone Ampero II, …) send nothing back anyway;
- one clear job makes the pedal simpler to set up and to use.

A Kemper or a GT-1000 can still be **controlled** with CC / PC like any other device; only the feedback is gone.
The code stays in the repository behind the two flags.

### 2. NiMH charging is back
The stock MeloAudio firmware could charge two AAA **NiMH** cells in the pedal; the upstream custom firmware could not
("battery management has not been considered"). This fork re-implements the stock charging mode
([`firmware/Core/Src/charge.c`](firmware/Core/Src/charge.c)), from the stock firmware's behaviour:

- **Hold Bank Up while switching on** (USB power connected, two NiMH AAA cells in).
- Screen: state and level in % on top, the stock-style battery with **8 bars** (the next one blinks while charging),
  the cells' voltage and the **estimated time left** at the bottom.
- The pedal's own charge circuit ends the charge → **FULL 100 %**, charger off; it tops up again only below 2.60 V.
- Safety: cells that read like alkalines at rest → **NOT NIMH!** and no charging; no USB → **NO USB**; a 5-hour cap.
- Any 5 V USB source works (phone charger, power bank, computer port).
- Never charge alkaline or 1.5 V lithium AAA cells.

### 3. On the display
- **Power icon**, top right of every bank screen: a battery with 3 / 2 / 1 / 0 bars when running on the cells, a
  USB plug when on USB (the pedal then takes nothing from the cells, and nothing charges them outside the charging mode).
- **Selected switch in large letters** (`Big_Label`, Global tab "Selected switch in large letters"): the top line as
  usual, and under it, in place of the eight labels, the lit switch's label — the preset you are on, e.g. **P01** —
  or the last one pressed, twice the large font.

### 4. Ready-made configurations for output-only rigs
Templates that only send MIDI, for example **Sonicake Pocket Master / Smart Box** and **Hotone Ampero II**
(8 presets on the 8 switches, effect blocks on long press, tuner on A+B). See [Templates](python/templates/).

---

## Power-on switches

| Hold while switching on | Result |
|---|---|
| **Bank Up** (not Bank Down) | NiMH charging mode |
| **Bank Down + D** | Firmware update (stock bootloader, always available; shows as `TSMIDIDFU` on Windows) |
| Any one of **1–4, A–D** | Safe mode: starts without sending anything |
| nothing | Normal start |

With the firmware running, **Bank Down + Bank Up for 2 s** opens the on-pedal editor. Updates from the web
configurator need nothing held.

## What you can put on the eight switches

Every switch (1–4 top row, A–D bottom row, in each of **32 banks**) has three lists of up to **10 commands**:

| Gesture | When it fires |
|---|---|
| **Short press** | on press (or on release if the switch also has a long / double press) |
| **Long press** | held past `Long_Press_ms` (100–2500 ms, default 500) |
| **Double press** | second press within `Double_Press_ms` (100–1000 ms, default 300) |
| **Two switches together** | up to 12 pairs (e.g. A+B), per bank or all banks, within `Combo_ms` |

Commands: **Program Change** (with Bank Select), **Control Change** (value on press, optional value on release,
toggle, relative / stepping), **Note**, **Pitch Bend**, **NRPN / RPN**, **SysEx** (16 stored strings, value
placeholder, Roland checksum), **MMC** / Start / Stop, **Song Select**, **tap tempo and MIDI clock**,
**bank / page / setlist** moves, **USB keyboard and media keys**, and helpers: waits, ramps, LFOs, step sequences,
values and conditions, macros, pressing another button.

Button options: label (4 characters), toggle with the cell drawn inverted, exclusive groups (one lit at a time, like
preset buttons), **Reload when lit** (pressing the lit button sends it again), momentary when held, global buttons,
cycle buttons, LED modes. Plus two expression pedals, setlists, 4 configuration slots, 128 preset names on the display.

The [user manual](docs/manual/en/README.md) (from upstream) describes every option. Its Kemper / GT-1000 two-way
sections do not apply to this build.

## Flashing

1. Windows only, once: install the WinUSB driver for **STM32 BOOTLOADER / TSMIDIDFU** with
   [Zadig](https://zadig.akeo.ie) (pedal in update mode, see step 2).
2. First time from the stock firmware: switch the pedal on holding **Bank Down + D** (display dark, LED 3 lit).
3. In the [web configurator](https://geppo1988.github.io/midi-commander-cfw/), **Firmware** tab: choose the `.dfu`
   from the [releases](https://github.com/geppo1988/midi-commander-cfw/releases) and click **Update**.

Flashing never touches the bootloader or your configuration; the stock MeloAudio firmware can always go back on.

## Building

As upstream ([CONTRIBUTING](CONTRIBUTING.md)): `pip install platformio`, then `platformio run -e midi_dfu`
(writes `artifacts/dfu/platformio-latest.dfu`). On Windows, build from a path without spaces (e.g. `subst M: <repo>`):
the linker map path is not quoted. The image must stay under 76 kB (`STM32F103RETX_FLASH_DFU.ld`).

## Credits

- @harvie256: project founder, original firmware, flash-based configuration and SysEx flashing tool
- @eliericha: 10 commands per button, Python tooling, macOS documentation
- @redcloud80: DMA and interrupt driven display driver
- @BenjaminJensen: expression pedal information
- @arasan95: GUI configurator, LED modes, HID keyboard output, dual expression filtering, sleep mode
- @Charles5150: the current firmware, web configurator, simulator, templates and manual this fork builds on
- This fork (@geppo1988): output-only build, NiMH charging mode, output-only templates

Licence: MIT, see [LICENSE](LICENSE) (`Copyright (c) 2021 D Harvie`). OpenMIDI data (`python/lib/openmidi.json`):
Apache-2.0. The upstream README is kept in [docs/UPSTREAM_README.md](docs/UPSTREAM_README.md).
