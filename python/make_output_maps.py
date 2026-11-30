#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Generate the output-only device maps of this fork: web/maps/*.csv + web/maps/index.json

A map is one bank saved as a song file (lib/songFile.py): the web configurator's Maps panel loads it into any bank
of the configuration being edited, like Load song. Every map only sends MIDI.

  Sonicake_PM_SB.csv          Pocket Master / Smart Box, stock MIDI map (any firmware):
                              A-D presets P01-P04, 1-4 presets P05-P08 (CC1, lit = current, Reload when lit),
                              long press = module on/off (CC 44-51, toggle 127 / 0), A+B = tuner (CC 58)
  Sonicake_PM_SB_CFW.csv      the same for the owner's CFW with the Custom MIDI map whose CC 44-51 rows toggle:
                              long press always sends 127, so the pedal and the Commander never drift apart
  Hotone_Ampero_II_8.csv      Ampero II: A-D patches 1-4, 1-4 patches 5-8 (PC 0-7), A+B = tuner (CC 60)

    python3 python/make_output_maps.py
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import pandas as pd  # noqa: E402
import lib.templateMaker as tm  # noqa: E402
from lib import webBridge as wb  # noqa: E402
from lib.configPacker import COMBO_COLUMNS  # noqa: E402
from lib.templateMaker import NO_SEND, full_range_pedals, global_settings, write_template  # noqa: E402
from make_demo_config import Demo  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, "..", "web", "maps"))
SPARE = 31                      # the combos' lists live here (a Song carries them along)
ORDER = (("A", 1), ("B", 2), ("C", 3), ("D", 4), ("1", 5), ("2", 6), ("3", 7), ("4", 8))
PM_MODULES = {"A": ("FX1", "44"), "B": ("DRV", "45"), "C": ("AMP", "46"), "D": ("IR", "47"),
              "1": ("EQ", "48"), "2": ("FX2", "49"), "3": ("DLY", "50"), "4": ("RVB", "51")}


def sonicake(d, bank, cfw):
    for btn, n in ORDER:
        d.cc(bank, btn, f"P{n:02d}", "1", on=str(n), off=NO_SEND, toggle="Y", ch="1")
        d.group(bank, btn, 1)
        d.reload_when_lit(bank, btn)
        label, cc = PM_MODULES[btn]
        d.long_press(bank, btn, CommandType="CC",
                     **{"Channel_(PC/CC/Note/PB)": "1", "Number_(PC/CC/Note)": cc, "OnValue_(CC/PB)": "127",
                        "OffValue_(CC)": NO_SEND if cfw else "0", "Toggle_(CC/PB/Note)": "N" if cfw else "Y"})
        d.long_label(bank, btn, label)
    d.cc(SPARE, "A", "TUNR", "58", toggle="Y", ch="1")
    return [{"Switches": "A+B", "Bank": str(bank), "Run_Bank": str(SPARE), "Run_Button": "A", "Run_List": "Short"}]


def ampero(d, bank):
    for btn, n in ORDER:
        d.pc(bank, btn, f"A{n:02d}", str(n - 1), ch="1")
    d.cc(SPARE, "B", "ATUN", "60", toggle="Y", ch="1")
    return [{"Switches": "A+B", "Bank": str(bank), "Run_Bank": str(SPARE), "Run_Button": "B", "Run_List": "Short"}]


MAPS = [
    ("Sonicake_PM_SB", "PMSB", "PM / SB", "Sonicake Pocket Master / Smart Box (stock MIDI map)",
     "A-D presets P01-P04, 1-4 presets P05-P08; long press = FX1 DRV AMP IR / EQ FX2 DLY RVB on/off; A+B tuner. "
     "Works with the stock firmware.", lambda d, b: sonicake(d, b, cfw=False)),
    ("Sonicake_PM_SB_CFW", "PMSB", "PM / SB", "Sonicake Pocket Master / Smart Box (CFW, Custom map toggles)",
     "As above, but a long press always sends 127: needs the CFW Custom MIDI map with CC 44-51 as toggles, "
     "so the pedal and the Commander never drift apart.", lambda d, b: sonicake(d, b, cfw=True)),
    ("Hotone_Ampero_II_8", "AMPR", "Ampero", "Hotone Ampero II, 8 patches",
     "A-D patches 1-4 (01-1..01-4), 1-4 patches 5-8 (02-1..02-4) by Program Change; A+B tuner.", ampero),
]


def build_one(stem, big, small, build):
    d = Demo()
    combos = build(d, 0)
    full_range_pedals(d)
    names = {0: (big, small), SPARE: ("SPAR", "combos")}
    tmp = os.path.join(OUT, f".{stem}.full.csv")
    orig = tm.write_config_csv
    tm.write_config_csv = lambda *a, **k: orig(*a, df_combos=pd.DataFrame(combos, columns=COMBO_COLUMNS), **k)
    try:
        write_template(tmp, d, names, global_settings(stem, "1", "11", "7"), f"{stem} (full, for the map)")
    finally:
        tm.write_config_csv = orig
    text = wb.csv_to_sections(open(tmp, "rb").read())
    assert wb.check(text) == "", wb.check(text)
    song = json.loads(wb.save_song(text, 0))
    os.remove(tmp)
    path = os.path.join(OUT, f"{stem}.csv")
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(song["text"])
    print(f"wrote {path}")
    return f"{stem}.csv"


def main():
    os.makedirs(OUT, exist_ok=True)
    index = []
    for stem, big, small, title, about, build in MAPS:
        index.append({"file": build_one(stem, big, small, build), "title": title, "about": about, "bank_name": big})
    with open(os.path.join(OUT, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=1)
        f.write("\n")
    print(f"wrote {os.path.join(OUT, 'index.json')}")
    # The same maps as a JS module: the Pages workflow copies web/*.js to the site (not web/maps/), so the page
    # gets its built-in maps from here
    js = os.path.join(OUT, "..", "maps.js")
    entries = [dict(e, csv=open(os.path.join(OUT, e["file"]), encoding="utf-8").read()) for e in index]
    with open(js, "w", encoding="utf-8", newline="\n") as f:
        f.write("// Generated by python/make_output_maps.py: do not edit by hand.\n"
                "// Built-in device maps: one bank each, as a song file (lib/songFile.py), loaded with Load song.\n")
        f.write("export const MAPS = " + json.dumps(entries, indent=1) + ";\n")
    print(f"wrote {os.path.normpath(js)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
