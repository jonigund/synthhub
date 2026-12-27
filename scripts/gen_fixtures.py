#!/usr/bin/env python3
"""Generate the default firmware-only setlist and routing assets."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    for folder in (ROOT / "assets/setlists", ROOT / "assets/routing"):
        folder.mkdir(parents=True, exist_ok=True)
    routing = {
        "schema": "cartucho.routing/1",
        "zones": [
            {"device": "generic-keyboard", "channel": "any", "noteLow": 48, "noteHigh": 59, "tracks": [1], "transpose": 0},
            {"device": "generic-keyboard", "channel": "any", "noteLow": 60, "noteHigh": 83, "tracks": [1], "transpose": 0},
            {"device": "generic-keyboard", "channel": "any", "noteLow": 84, "noteHigh": 108, "tracks": [1], "transpose": 0},
        ],
        "controls": [],
    }
    (ROOT / "assets/routing/default.json").write_text(json.dumps(routing, indent=2) + "\n", encoding="utf-8")
    setlist = {
        "schema": "cartucho.setlist/1",
        "name": "Setlist exemplo",
        "songs": [{
            "name": "Inicial", "key": "C", "mode": "major", "bpm": 120, "routing": "default.json",
            "tracks": [{"slot": 1, "type": "firmware", "firmware": "atelier", "volume": 1}],
        }],
    }
    (ROOT / "assets/setlists/default.json").write_text(json.dumps(setlist, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
