#!/usr/bin/env python3
"""glu2pack.py — Armies of War (J2ME) -> open data pack for the C++ rewrite.

Reads the extracted files of the user's own JAR (never the JAR itself, never
any network) and writes an open data pack:

    data/
      map.json        (Fase 0 map, copied verbatim)
      leaders.json    (6 leaders from ir[] + portrait PNG references)
      armies.json     (6 armies from is[])
      strings.json    (per-language string tables, entries keyed by ID)
      sprites/...     (PNGs extracted from .glu aggregates / raw PNG files)
      audio/*.mid     (13 MIDI files, byte-identical copies)
      rules.json      (verified balance numbers; TODOs marked, never invented)
      cheats.json     (the 3 original q.java cheat codes as data)

Read-only against the inputs: nothing under extracted/ or decompiled/ is
written. Re-runnable: same inputs -> same outputs. Also writes
VALIDATION.md (project root): every ID the code references vs what the data
pack contains, what is missing, and what is still TODO.

Verified sources (see ANALYSIS.md, MAP-DATA-FINDINGS.md, LEADER-MOD.md):
  - .glu TOC layout: interleaved (id, offset) pairs — h.Y(), h.java:10994-11040
  - Resource ID scheme: bit 0x20000000 = aggregate member, byte 2 = aggregate
    number (0xFF = active language aggregate), low 15 bits = entry id
  - Language mapping (INIT_DATA, 1c.glu entry 261): en=9, fr=4, it=1, de=3,
    es=a, pt=5, ptbr=8
  - Leaders ir[] h.java:734; armies is[] h.java:735; portraits it[]/iu[]
    h.java:736-737; win objectives b.java; reinforcement e.java; dice
    h.java:3642,9087; cheats q.java; defaults l.java

Usage:
  python3 tools/glu2pack.py [--extracted DIR] [--decompiled DIR]
                            [--phase0-map FILE] [--out DIR]
                            [--validation FILE]
Defaults are relative to this script (project root = parent of tools/).
"""
import argparse
import json
import os
import re
import shutil
import struct
import sys

# ---------------------------------------------------------------------------
# Verified constants (from the decompile — see module docstring for sources)
# ---------------------------------------------------------------------------
JAR_SHA256 = "4edaa22089fb3bc18307313a85e07e9d6905b4d9ab9f61a45c7b8f3d58eed829"
JAR_NAME = "war_de_en_es_fr_it_pt_SonyEricsson_SatioU1.jar"

LANG_AGG = {"en": "9", "fr": "4", "it": "1", "de": "3",
            "es": "a", "pt": "5", "ptbr": "8"}

# h.java:734 ir[] — leader name string IDs (full resource IDs)
LEADER_IDS = [570360080, 570360379, 570360436,
              570360157, 570360204, 570360134]
LEADER_SLOTS = ["mcarthur", "lopez", "schneider", "abdul-aalim",
                "sokolova", "rong-yong"]
# h.java:736-737 it[] (landscape 210x120) / iu[] (standing portrait)
LEADER_IT_IDS = [570557003, 570556796, 570556710,
                 570556804, 570556728, 570556994]
LEADER_IU_IDS = [570556820, 570556715, 570557014,
                 570556956, 570557008, 570557069]

# h.java:735 is[] — army name string IDs (slot order 0-5)
ARMY_IDS = [570360342, 570360316, 570360127,
            570360178, 570360442, 570360359]

# b.java a[] — win-objective description string IDs (objectives 0-13 use [0:14])
WIN_TEXT_IDS = [570360113, 570360142, 570360269, 570360445, 570360393,
                570360097, 570360320, 570360116, 570360167, 570360411,
                570360070, 570360327, 570360367, 570360214,
                570360113, 570360142, 570360269, 570360445, 570360393,
                570360097]

# o.java a[] — continent name string IDs (slot order 0-5)
CONTINENT_IDS = [570360439, 570360236, 570360309,
                 570360250, 570360234, 570360452]

PNG_MAGIC = b"\x89PNG\r\n\x1a\n"

# ---------------------------------------------------------------------------
# .glu TOC parsing (corrected interleaved layout — MAP-DATA-FINDINGS.md §2)
# ---------------------------------------------------------------------------

def parse_glu(path):
    """Parse one .glu file. Returns a dict describing it.

    type: 'png' (raw PNG file), 'aggregate' (valid TOC), 'raw' (anything
    else: raw binary stream, too small, or a header that fails validation).
    """
    data = open(path, "rb").read()
    if data[:4] == b"\x89PNG":
        return {"type": "png", "size": len(data)}
    if len(data) < 8:
        return {"type": "too_small", "size": len(data)}
    flag, count = struct.unpack_from(">HH", data, 0)
    seq = bool(flag & 0x8000)
    off32 = bool(flag & 0x4000)
    if count == 0 or count > 2000:
        return {"type": "raw", "size": len(data), "flag": flag, "count": count}
    need = 4 + (2 if seq else count * 2) + count * (4 if off32 else 2) + 4
    if len(data) < need:
        return {"type": "raw", "size": len(data), "flag": flag, "count": count}
    pos = 4
    ids, offs = [], []
    if seq:
        start = struct.unpack_from(">H", data, pos)[0]
        pos += 2
        ids = list(range(start, start + count))
        offs = list(struct.unpack_from(">%d%s" % (count, "I" if off32 else "H"),
                                        data, pos))
        pos += count * (4 if off32 else 2)
    else:
        # interleaved (id, offset) pairs — h.Y() reads one id then one offset
        for _ in range(count):
            ids.append(struct.unpack_from(">H", data, pos)[0])
            pos += 2
            if off32:
                offs.append(struct.unpack_from(">I", data, pos)[0])
                pos += 4
            else:
                offs.append(struct.unpack_from(">H", data, pos)[0])
                pos += 2
    end = struct.unpack_from(">I", data, pos)[0]
    pos += 4
    offs_all = offs + [end]
    hdr_ok = (pos == 4 + count * 2 + 4 + (count * 2 if off32 else 0)
              + (2 if seq else 0) + (0 if seq else count * 2))
    mono = all(offs_all[i] <= offs_all[i + 1] for i in range(count))
    within = offs_all[0] >= pos and end <= len(data)
    entries = [{"id": ids[i], "off": offs_all[i],
                "size": offs_all[i + 1] - offs_all[i]} for i in range(count)]
    valid = hdr_ok and mono and within and end == len(data)
    return {"type": "aggregate" if valid else "raw",
            "size": len(data), "flag": flag, "count": count,
            "seq": seq, "off32": off32, "hdr_ok": hdr_ok, "mono": mono,
            "within": within, "hdr_bytes": pos, "end": end,
            "entries": entries, "valid": valid}


def get_entry(data, info, entry_id):
    """Raw bytes of one aggregate entry, or None if the id is absent."""
    for e in info["entries"]:
        if e["id"] == entry_id:
            return data[e["off"]:e["off"] + e["size"]]
    return None


def decode_res_id(v):
    """Decode a Glu resource ID into (kind, ...) — MAP-DATA-FINDINGS.md §2.

    ('lang', entry)        byte 2 == 0xFF: entry of the active language agg.
    ('agg', agg_no, entry) aggregate member (agg_no 0-255, hex file name).
    ('direct', file_no)    raw file: "/<hex(file_no)>.glu" (or .mid etc).
    ('remap', v)           type 0x06000000: remapped through dq[] at runtime.
    ('sentinel', v)        0x02000000 (empty resource) or 0x20000000
                           (aggregate-member bit with agg 0 / entry 0):
                           explicit "no resource" markers, not references.
    ('other', v)           anything else (incl. plain small ints).
    """
    if v == 0x02000000 or v == 0x20000000:
        return ("sentinel", v)
    if v & 0x20000000:
        agg = (v >> 16) & 0xFF
        entry = v & 0x7FFF
        if agg == 0xFF:
            return ("lang", entry)
        return ("agg", agg, entry)
    if (v & 0xFF000000) == 0x02000000:
        return ("direct", v & 0xFFFF)
    if (v & 0x1F000000) == 0x06000000:
        return ("remap", v)
    return ("other", v)


# ---------------------------------------------------------------------------
# PNG helpers (chunk-walk: only complete, IEND-terminated PNGs are extracted)
# ---------------------------------------------------------------------------

def png_dims(blob):
    """(width, height) from IHDR, or None if not a PNG."""
    if blob[:8] != PNG_MAGIC or len(blob) < 24:
        return None
    w, h = struct.unpack_from(">II", blob, 16)
    return (w, h)


def png_total_length(data, off):
    """Length of the complete PNG starting at off, or None if truncated."""
    if data[off:off + 8] != PNG_MAGIC:
        return None
    pos = off + 8
    first = True
    try:
        while pos + 8 <= len(data):
            ln, typ = struct.unpack_from(">I4s", data, pos)
            pos += 8
            if first and typ != b"IHDR":
                return None
            first = False
            if typ == b"IHDR" and ln != 13:
                return None
            if pos + ln + 4 > len(data):
                return None
            pos += ln + 4
            if typ == b"IEND":
                return pos - off
        return None
    except struct.error:
        return None


def find_embedded_pngs(chunk):
    """All complete PNGs inside a non-PNG entry chunk: [(offset, bytes)]."""
    out = []
    start = 0
    while True:
        off = chunk.find(PNG_MAGIC, start)
        if off < 0:
            break
        ln = png_total_length(chunk, off)
        if ln is not None:
            out.append((off, chunk[off:off + ln]))
            start = off + ln
        else:
            start = off + 1
        if len(out) >= 4:
            break
    return out


# ---------------------------------------------------------------------------
# Small utilities
# ---------------------------------------------------------------------------

def dump_json(path, obj):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(obj, f, ensure_ascii=False, indent=1)
        f.write("\n")


def load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def decode_entry_text(raw):
    """Decode one language-aggregate entry. Returns (text|None, status).

    status: 'ok' | 'empty' (0 bytes) | 'non_utf8' (bytes are not UTF-8).
    '|' inside a string is the in-game line break — kept as-is.
    """
    if len(raw) == 0:
        return None, "empty"
    try:
        return raw.decode("utf-8"), "ok"
    except UnicodeDecodeError:
        return None, "non_utf8"


# ---------------------------------------------------------------------------
# Builders
# ---------------------------------------------------------------------------

def build_strings(extracted, log):
    """strings.json — one table per language, keyed by entry id (as string)."""
    tables = {}
    meta = {"source_jar": JAR_NAME, "source_jar_sha256": JAR_SHA256,
            "note": "Entry ids are the aggregate TOC ids. '|' inside a "
                    "string is the in-game line break. null = entry exists "
                    "in the TOC but holds no decodable UTF-8 text "
                    "(empty or binary); see per-language _meta.",
            "languages": {}}
    for lang, agg_hex in LANG_AGG.items():
        fname = "%s.glu" % agg_hex
        path = os.path.join(extracted, fname)
        info = parse_glu(path)
        assert info["type"] == "aggregate", "%s is not a valid aggregate" % fname
        data = open(path, "rb").read()
        table, empty, non_utf8 = {}, [], []
        for e in info["entries"]:
            raw = data[e["off"]:e["off"] + e["size"]]
            text, status = decode_entry_text(raw)
            table[str(e["id"])] = text
            if status == "empty":
                empty.append(e["id"])
            elif status == "non_utf8":
                non_utf8.append(e["id"])
        tables[lang] = table
        meta["languages"][lang] = {
            "source_file": fname, "entries": len(info["entries"]),
            "decoded": len(table) - len(empty) - len(non_utf8),
            "empty_entries": empty, "non_utf8_entries": non_utf8}
        log("strings: %s <- %s: %d entries, %d decoded, %d empty, "
            "%d non-utf8" % (lang, fname, len(info["entries"]),
                             len(table) - len(empty) - len(non_utf8),
                             len(empty), len(non_utf8)))
    out = {"_meta": meta}
    out.update(tables)
    return out


def build_leaders(extracted, out_sprites_dir, strings, log):
    """leaders.json + portrait PNGs from 2.glu (it[]/iu[])."""
    agg2_path = os.path.join(extracted, "2.glu")
    info2 = parse_glu(agg2_path)
    assert info2["type"] == "aggregate", "2.glu is not a valid aggregate"
    data2 = open(agg2_path, "rb").read()
    leaders = []
    os.makedirs(os.path.join(out_sprites_dir, "leaders"), exist_ok=True)
    for slot in range(6):
        slug = LEADER_SLOTS[slot]
        name_id = LEADER_IDS[slot]
        _, entry = decode_res_id(name_id)
        names = {}
        for lang in LANG_AGG:
            names[lang] = strings[lang].get(str(entry))
        portraits = {}
        for kind, ids, suffix in (("landscape", LEADER_IT_IDS, ""),
                                  ("standing", LEADER_IU_IDS, "_standing")):
            _, _, pentry = decode_res_id(ids[slot])
            raw = get_entry(data2, info2, pentry)
            if raw is None or raw[:4] != b"\x89PNG":
                raise SystemExit("leader slot %d: portrait entry %d in 2.glu "
                                 "is missing or not a PNG" % (slot, pentry))
            dims = png_dims(raw)
            fname = "leaders/%s%s.png" % (slug, suffix)
            with open(os.path.join(out_sprites_dir, fname), "wb") as f:
                f.write(raw)
            portraits[kind] = {"file": "sprites/" + fname,
                               "source": "2.glu entry %d" % pentry,
                               "width": dims[0], "height": dims[1],
                               "bytes": len(raw)}
        leaders.append({
            "slot": slot,
            "name_id": name_id,
            "string_entry": entry,
            "name": names["en"],
            "names_by_lang": names,
            "portrait": portraits["landscape"],
            "portrait_standing": portraits["standing"],
        })
        log("leader slot %d: %s (entry %d), portraits %s / %s"
            % (slot, names["en"], entry,
               portraits["landscape"]["width"],
               portraits["standing"]["width"]))
    return leaders


def build_armies(strings, log):
    """armies.json — names from is[] (h.java:735).

    Colours are NOT in the decompile as RGB constants: the badge renderer
    (h.java:6702) picks a per-army sprite via l.a().f[owner], so the colour
    lives in sprite assets, not in a table. Recorded as null + TODO.
    """
    armies = []
    for slot, sid in enumerate(ARMY_IDS):
        _, entry = decode_res_id(sid)
        names = {lang: strings[lang].get(str(entry)) for lang in LANG_AGG}
        armies.append({
            "slot": slot,
            "name_id": sid,
            "string_entry": entry,
            "name": names["en"],
            "names_by_lang": names,
            "color_rgb": None,
            "color_note": "TODO: no RGB table in the decompile; the badge "
                          "colour comes from per-army sprites "
                          "(h.java:6702, sprite indexed by army slot).",
        })
        log("army slot %d: %s (entry %d)" % (slot, names["en"], entry))
    return armies


def build_rules(strings, log):
    """rules.json — only values verified from the decompile. Everything
    else is an explicit TODO; no number is invented."""
    def en_text(sid):
        _, entry = decode_res_id(sid)
        return strings["en"].get(str(entry))

    # Army names by slot (is[], h.java:735) — needed to decode which army
    # each elimination objective's DISPLAY text names.
    army_names = []
    for sid in ARMY_IDS:
        _, entry = decode_res_id(sid)
        army_names.append(strings["en"].get(str(entry)))

    objectives = []
    # b.java c(): cases 0-5 = eliminate the player with army slot f==N.
    # BUT the display text (b.a[N]) names a DIFFERENT army for 5 of the 6
    # objectives — verified from the raw strings, e.g. objective 0 checks
    # f==0 (Blue Army, slot 0) while its text says "Destroy the Green
    # Army." (slot 1). Only objective 3 matches. This is a quirk of the
    # original game (check array and text array authored in different
    # orders); a faithful rewrite must reproduce BOTH the check and the
    # text. Both slots are recorded below; see win_objectives_note.
    for i in range(6):
        text = en_text(WIN_TEXT_IDS[i])
        m = re.match(r"Destroy the (\w+) Army\.", text or "")
        text_slot = None
        if m:
            want = m.group(1) + " Army"
            if want in army_names:
                text_slot = army_names.index(want)
        objectives.append({
            "objective": i, "type": "eliminate_player",
            "eliminates_player_with_army_slot": i,
            "display_text_names_army_slot": text_slot,
            "text_id": WIN_TEXT_IDS[i], "text_en": text,
        })
    # cases 6-11 = continent combos (b.java c(); a(p,c) = owns ALL of c).
    combos = {6: {"all": [1, 4]},
              7: {"all": [5, 2]},
              8: {"all": [3, 0], "any_of": [1, 2, 4, 5]},
              9: {"all": [3, 4], "any_of": [1, 2, 0, 5]},
              10: {"all": [1, 2]},
              11: {"all": [5, 0]}}
    for i in range(6, 12):
        objectives.append({
            "objective": i, "type": "own_continents",
            "continents": combos[i]["all"],
            **({"any_of_one_of": combos[i]["any_of"]}
               if "any_of" in combos[i] else {}),
            "text_id": WIN_TEXT_IDS[i], "text_en": en_text(WIN_TEXT_IDS[i]),
        })
    # cases 12,14-19 = own >= 24 territories; case 13 = >= 18 territories
    # with >= 2 units each (e.a(l, player, 2)).
    for i in (12, 14, 15, 16, 17, 18, 19):
        objectives.append({
            "objective": i, "type": "territory_count", "min": 24,
            "text_id": WIN_TEXT_IDS[12], "text_en": en_text(WIN_TEXT_IDS[12]),
            "note": "b.java c() cases 12,14-19 share this rule; "
                    "b.java a() clamps display of objectives >= 14 to "
                    "text 12.",
        })
    objectives.append({
        "objective": 13, "type": "territories_with_min_units",
        "min": 18, "min_units": 2,
        "text_id": WIN_TEXT_IDS[13], "text_en": en_text(WIN_TEXT_IDS[13]),
    })
    objectives.sort(key=lambda o: o["objective"])

    rules = {
        "_meta": {
            "source": "decompiled sources (Vineflower 1.12.0)",
            "rule": "Every value here is traced to a cited line. "
                    "Anything not yet traced is listed under _todo, "
                    "never filled with a guess.",
        },
        "dice": {
            "faces": 6,
            "roll": "abs(Random.nextInt()) % 6  (values 0-5 = faces 1-6)",
            "attacker_dice": "min(attacker_units - 1, 3)",
            "defender_dice": "min(defender_units, 3)",
            "comparison_and_casualties": "Both sides' dice are sorted "
                    "descending and compared pairwise, min(att_dice, "
                    "def_dice) pairs. A tie (attacker die <= defender die) "
                    "costs the ATTACKER a unit (cj[0]++); otherwise the "
                    "defender loses one (cj[1]++).",
            "note": "Defender max 3 dice differs from classic Risk (2) — "
                    "verified h.java:3642-3644 (ST_BATTLE_DICE_ROLL).",
            "_sources": ["h.java:9087 (roll)", "h.java:3642 (dice counts)",
                         "h.java:9083-9120 (h.i dice roll)",
                         "h.java:9129-9133 (comparison + cj[0]/cj[1])"],
        },
        "reinforcement": {
            "base": "max(territories_owned / 2, 3)",
            "continent_bonus": {"0": 2, "1": 5, "2": 3, "3": 5, "4": 2,
                                "5": 7},
            "continent_names": ["South America", "North America", "Africa",
                                "Europe", "Oceania", "Asia"],
            "card_trade_bonus": "l.F (cardTradeBonusFlag) is set by "
                                "trading a set in the exchange phase; the "
                                "total then adds the PREVIOUS trade value "
                                "e.d() (state 105 entry, h.java:105). l.s is "
                                "NOT a card flag: it is the "
                                "'conquered a territory this turn' flag "
                                "(e.java:226, set h.java:1508/1550/1562, "
                                "reset at state 101).",
            "ai_double_continent_bonus_note": "UNVERIFIED QUIRK (needs a "
                                "runtime check against the real game): the AI "
                                "receives its continent bonus TWICE -- once "
                                "inside B via e.d() at state 127 entry "
                                "(h.java:1724-1725) and once via d.b() inside "
                                "d.e() (d.java:208-209). The C++ engine "
                                "reproduces this faithfully; see "
                                "cpp/src/gen/game_engine.h.",
            "o_b_sort_bug_note": "o.b() (o.java:460-475) copies continent "
                                "4's count into slot 5 (var1[5] = n[][4]); "
                                "the engine reproduces it. Continent 5 "
                                "(Asia) therefore sorts by Oceania's count.",
            "_sources": ["e.java: b() base", "e.java: a(int,l) continent "
                         "bonus", "e.java: d() total"],
        },
        "cards": {
            "hand_limit": 5,
            "deck": "44 rows (l[][], h.m h.java:8086): a random permutation "
                    "of the 44 card ids; row = [card_id, owner]. Hands "
                    "store deck ROW indices, not card ids. Deal (h.o, "
                    "h.java:8143): first empty hand slot, then the first "
                    "free row scanning forward from the deck pointer l.q "
                    "(wraps mod 44). Card table ay (h.java:236-280): 44 "
                    "rows, types 14/14/14/2; wildcards are rows 42-43 "
                    "(both string id 570360138); the other 42 cards map "
                    "1:1 to the 42 territories.",
            "trade_in_sequence_next": [4, 6, 8, 10, 12, 15, 25, 30, 35],
            "trade_in_formula_next": "e.c() -- the value the NEXT trade "
                    "will be worth, for trade count r: r<5 -> 4+2r; r==5 "
                    "-> 15; r>5 -> (r-1)*5 (continues +5 per exchange).",
            "trade_in_value_received": [2, 4, 6, 8, 10, 12, 15, 25, 30, 35],
            "trade_in_formula_received": "e.d() -- the value a trade "
                    "ACTUALLY pays, computed BEFORE r++ (h.a, "
                    "h.java:8239-8244): var1 = r-1; var1<5 -> 4+2*var1; "
                    "var1==5 -> 15; else (var1-1)*5. So the very first "
                    "trade of a game pays 2, not 4. Owned traded-card "
                    "territories also get +2 units each (state 106).",
            "set_rule": "3 cards form a set if all the same type OR all "
                        "different; type 3 = wildcard (matches anything)",
            "_sources": ["e.java: c()/d() trade values",
                         "e.java: a(int,int,int) set check",
                         "e.java: a()=5 hand slots, b()=3 cards per set",
                         "h.java:8086 (deck build h.m)",
                         "h.java:8143 (deal h.o)",
                         "h.java:8192 (valid sets h.q)",
                         "h.java:8239-8244 (trade h.a)"],
        },
        "setup": {
            "territories_per_player": "42 / D (remainder +1 in placement "
                    "order); each territory starts with 1 unit (o.a, "
                    "o.java:241-330). Single-player: the player holding "
                    "player 0's eliminate-target slot is placed FIRST "
                    "(random), then player 0 CLUSTERED (50%/35%/10% by "
                    "E=0/1/2), then the rest (random).",
            "first_round_pool": "Base reinforcement only "
                    "(max(territories/2, 3)) plus the continent bonus for "
                    "any wholly-owned continent (states 152/160/149-150). "
                    "For 3 players that is 7 each (42 + 3x7 = 63 units on "
                    "the map after round 1).",
            "_sources": ["o.java:241-330 (o.a distribution)",
                         "h.java: states 152/160/142-144 (first round)"],
        },
        "win_objectives": objectives,
        "win_objectives_note": "Objectives 0-5: the elimination CHECK "
            "(b.java c(), f==N) and the DISPLAY TEXT (b.java a[N]) name "
            "different armies for 5 of 6 objectives — e.g. objective 0 "
            "is won by eliminating the player with army slot 0 (Blue) "
            "but its text says 'Destroy the Green Army.' (slot 1). Only "
            "objective 3 matches (Yellow). Both slots are recorded per "
            "objective above. A faithful rewrite must reproduce both the "
            "check and the text; do NOT 'fix' the text to match the "
            "check without noting it as a behaviour change.",
        "objective_assignment": {
            "pool": "14 objectives (0-13); the objective matching the "
                    "player's own army slot is excluded; if the random "
                    "pick equals the player's own slot it becomes "
                    "objective+14 (falls back to the >=24-territory "
                    "display).",
            "_sources": ["b.java: d() assignment", "b.java: a()/b() display"],
        },
        "defaults": {
            "players": 3,
            "human_players": 2,
            "difficulty_E": 0,
            "multiplayer_H": False,
            "notes": {
                "human_players": "Inferred from setup code: the first b "
                                 "players are human (g=0) with chosen "
                                 "army slots from c[] (h.java:957-973); "
                                 "l.b defaults to 2 (l.java).",
                "difficulty_E": "E in {0,1,2} indexes the AI tables "
                                "(d.a/b/c); the UI label for E is TODO.",
                "multiplayer_H": "H=true selects the multiplayer "
                                 "configuration branch (h.java:951-973).",
            },
        },
        "ai": {
            "auto_resolve_win_pct_by_difficulty_E": [37, 42, 48],
            "auto_resolve_note": "AI battle (h.j, h.java:9147): while "
                                 "attacker losses < cap and defender losses "
                                 "< defender units, the DEFENDER loses a "
                                 "unit with probability a[E]% (37/42/48) and "
                                 "the attacker loses otherwise. cj[0] = "
                                 "attacker losses, cj[1] = defender losses "
                                 "(same mapping as the dice comparison, "
                                 "h.java:9129-9133). The loss cap is d.h "
                                 "(d.java:634-662): (units-1) * pct / 100, "
                                 "pct by leader 70-100 / 30-70 / 30-100, "
                                 "minimum 1.",
            "tables_d_b_c": "d.b[continent][phase] = {targetContinent, "
                            "slot, ...} (phase 0 has only [0]); "
                            "d.c[continent][slot] = territory-name string "
                            "ids, resolved by d.a(n) to d[continent][slot] "
                            "territory lists (19 of 42 territories are "
                            "covered). d.f = first phase whose [0] "
                            "continent the player owns >=1 territory in. "
                            "d.g ranges: reinforce targets L0 1-4, L1 4-6, "
                            "L2 1-6; attacks L0 4-8, L1 2-4, L2 2-8; moves "
                            "E0 3-7, E1 7, E2 7-15. d.e continent-focus "
                            "thresholds 85/50/70; d.f chance thresholds "
                            "85/40/50; occupation d.i: L0 min(n-1,3), L1 "
                            "min(var4, n-var4), L2 random 1..var4.",
            "_sources": ["h.java:9147 j()", "d.java: a={37,42,48}",
                         "d.java:62-122 (leader tables d.a/b/c)",
                         "d.java:124-153 (move d.a)",
                         "d.java:155-336 (distribute d.b/d.c/d.d/d.e/d.f)",
                         "d.java:337-500 (target continent d.h)",
                         "d.java:501-682 (focus/chance/cap/occupation)"],
        },
        "map": {
            "territories": 42, "continents": 6, "edges": 79,
            "size": [2608, 1121],
            "_source": "map.json (Fase 0, MAP-DATA-FINDINGS.md)",
        },
        "_todo": [
            "Meaning of difficulty/mode E (0/1/2) in the UI (which label "
            "the setup screen shows for each E). The AI tables indexed "
            "by E are traced (see ai above); only the UI label is open.",
            "Army colours (RGB): no table in the decompile; colours come "
            "from per-army sprites (see armies.json).",
            "RUNTIME CHECK (not a decompile question): does the real game "
            "give the AI its continent bonus twice (see "
            "reinforcement.ai_double_continent_bonus_note)? Compare a "
            "long AI turn's reinforcement against the original.",
            "RUNTIME CHECK: o.b() continent-5 sort bug (see "
            "reinforcement.o_b_sort_bug_note) -- confirm Asia sorts by "
            "Oceania's count in the original's target selection.",
        ],
    }
    log("rules: dice, reinforcement, cards, %d objectives, defaults, ai "
        "written (verified values only; %d TODOs)"
        % (len(objectives), len(rules["_todo"])))
    return rules


def build_cheats(log):
    """cheats.json — the 3 original q.java cheat codes as data.

    All 3 codes are now fully mapped, including code 0 (2026-12-10):
    its flag h.q is written only by q.a() and read only at h.java:5444
    (az()), where it decides what the skip key does during an AI turn.
    Physical keys are resolved from the key map h.L() (h.java:10272):
    code 0 = 3-6-9, code 1 = 1-2-3, code 2 = 6-6-6 (O() tests
    (cw & code) != 0, so '2' (262400) matches 262144 and '6' (16416)
    matches 16384).
    """
    cheats = {
        "_meta": {
            "source": "decompiled/q.java (detector) + h.java (effects)",
            "key_codes_note": "Key sequences are raw Glu key-state mask "
                              "bits (h.O(int) tests (cw & code) != 0). "
                              "Physical keys resolved from h.L() "
                              "(h.java:10272): code 0 = 3-6-9, code 1 = "
                              "1-2-3, code 2 = 6-6-6.",
            "detector_note": "q.c() matches the sequence in order; a "
                             "wrong key resets the match (d=0).",
            "effect_spec_note": "effect_spec is the machine-readable "
                                "engine effect (Fase 2b). kinds: "
                                "\"toggle_flag\" {flag: \"q\"} (cheat 0: "
                                "flips h.q; the jump happens only when "
                                "the skip key is pressed during an AI "
                                "turn, az() h.java:5444), \"deal_cards\" "
                                "{count} (cheat 1: h.o x count), "
                                "\"toggle_rigged_dice\" (cheat 2: gg "
                                "flag), \"jump_to_state\" {state: 138} "
                                "(mod cheats: jump to ST_AI_TURN_SUMMARY, "
                                "valid only during an AI turn -- the same "
                                "restriction az() applies to cheat 0; "
                                "firing it on a human turn is ignored). "
                                "\"none\" (or absent) = detector-only, "
                                "log on fire. Only state 138 is a "
                                "supported jump target.",
        },
        "cheats": [
            {
                "id": 0,
                "keys": [131072, 16384, 2048],
                "keys_physical": "3-6-9",
                "trigger": "press 3, 6, 9 in order during play; each "
                           "entry toggles h.q",
                "effect": "skip AI turn to AI turn summary (state 138) "
                          "when the skip key is pressed during an AI "
                          "turn; without it the same key only "
                          "fast-forwards the AI turn",
                "effect_spec": {"kind": "toggle_flag", "flag": "q"},
                "effect_status": "VERIFIED",
                "detail": "h.q is written only by q.a() (toggle on each "
                          "3-6-9 entry) and read only at h.java:5444 in "
                          "az(). az() handles the skip key (mask bit 22 / "
                          "4194304: the '+' softkey Command, h.a(Command) "
                          "P(20971520), and the touch '+' zone in h.J(); "
                          "also polled as O(4194304) in tick states). The "
                          "q branch runs only when g() is false, i.e. the "
                          "current player is AI (l.a().g[ad] != 0, "
                          "h.java:6485), and ed is not 138/199/200. "
                          "q=true: F=false and next state 138 "
                          "(ST_AI_TURN_SUMMARY; entry at h.java:1892 sets "
                          "v=false and calls b(F), which centres the map "
                          "on a territory that changed hands if any; HUD "
                          "title 'ENEMY TURN', body 'Check here to view "
                          "the territories conquered by the enemy in this "
                          "turn and press SKIP to proceed.'). q=false: "
                          "v=true (AI fast-forward: AI states preset ae "
                          "300/700/2500 at h.java:1773/1782/1800, state "
                          "159 is skipped at h.java:4729, and the "
                          "'PROCESSING...' popup is drawn at "
                          "h.java:5917), widgets reset via a(l.a()), "
                          "minimal HUD, popup -15 'PROCESSING...' "
                          "(f.o, Z(570360387), entry 579). Correction of "
                          "the earlier note: the q=false branch does NOT "
                          "quit to the menu and does NOT save — a(l.a()) "
                          "only resets UI widgets (h.a(l): r.e(0) per "
                          "widget + w()), and no state change to a menu "
                          "happens in this branch. On human turns (g() "
                          "true) az() never reads q, so the cheat has no "
                          "effect there.",
                "_sources": ["q.java", "h.java:143 (field)",
                             "h.java:5321 (az)", "h.java:5444",
                             "h.java:6485 (g)", "h.java:10272 (L)",
                             "h.java:1892 (state 138 entry)",
                             "h.java:1773/1782/1800 (ae presets)",
                             "h.java:4729 (skip 159)", "h.java:5917 "
                             "(PROCESSING popup)", "f.java:2249 (popup "
                             "-15 content)", "h.java:10721 (a(l))"],
            },
            {
                "id": 1,
                "keys": [524288, 262144, 131072],
                "keys_physical": "1-2-3",
                "effect": "deal 5 cards to the current player",
                "effect_spec": {"kind": "deal_cards", "count": 5},
                "effect_status": "VERIFIED",
                "detail": "Calls h.o(current_player) 5 times; h.o(int) "
                          "deals the next free card from the deck into the "
                          "player's first empty hand slot (max 5). "
                          "h.ad = current player index (turn).",
                "_sources": ["q.java", "h.java:8143 (o(int))",
                             "h.java:206 (ad)"],
            },
            {
                "id": 2,
                "keys": [16384, 16384, 16384],
                "keys_physical": "6-6-6",
                "trigger": "press the same key 3 times in a row during play",
                "effect": "toggle rigged dice (attacker advantage)",
                "effect_spec": {"kind": "toggle_rigged_dice"},
                "effect_status": "VERIFIED",
                "detail": "ON: h.M() sets gg=true -> attacker dice are "
                          "always 6 (face value), defender dice are "
                          "0-4 (never 6). OFF: h.O() sets gg=false -> "
                          "normal dice. The opposite mode (gh=true, both "
                          "sides roll 1) is only reachable from the hidden "
                          "debug menu (h.java:4849/4867, touch strip / key "
                          "codes 32768/16384), not from this cheat code. "
                          "Tie rule (traced Fase 2b, h.java:9129-9133): "
                          "dice are compared pairwise after sorting "
                          "descending; a tie (attacker die <= defender "
                          "die) costs the ATTACKER a unit.",
                "_sources": ["q.java", "h.java:9351 (M)", "h.java:9361 (O)",
                             "h.java:9083-9120 (h.i dice roll)",
                             "h.java:4849/4867 (debug menu)"],
            },
        ],
    }
    log("cheats: 3 codes written (3 VERIFIED)")
    return cheats


def build_sprites(extracted, out_sprites_dir, log):
    """Extract every complete PNG from .glu files.

    Only entries that ARE complete PNGs (magic + chunk walk to IEND) are
    written. Everything else is counted in the report — never faked.
    Returns a per-file report dict.
    """
    report = {}
    for fname in sorted(os.listdir(extracted)):
        if not fname.endswith(".glu"):
            continue
        path = os.path.join(extracted, fname)
        info = parse_glu(path)
        stem = fname[:-4]
        if info["type"] == "png":
            dest_dir = os.path.join(out_sprites_dir, "raw")
            os.makedirs(dest_dir, exist_ok=True)
            shutil.copyfile(path, os.path.join(dest_dir, stem + ".png"))
            dims = png_dims(open(path, "rb").read())
            report[fname] = {"kind": "raw_png", "pngs": 1,
                             "files": ["raw/%s.png" % stem],
                             "dims": [dims]}
            log("sprites: %s is a raw PNG %sx%s" % (fname, dims[0], dims[1]))
            continue
        if info["type"] != "aggregate":
            report[fname] = {"kind": "raw_stream",
                             "note": "not an aggregate (fails TOC "
                                     "validation); no entries parsed",
                             "size": info["size"]}
            log("sprites: %s is a raw stream (%d B) — skipped"
                % (fname, info["size"]))
            continue
        data = open(path, "rb").read()
        dest_dir = os.path.join(out_sprites_dir, stem)
        written, embedded, skipped = [], [], []
        for e in info["entries"]:
            chunk = data[e["off"]:e["off"] + e["size"]]
            if chunk[:4] == b"\x89PNG":
                ln = png_total_length(chunk, 0)
                if ln == len(chunk):
                    os.makedirs(dest_dir, exist_ok=True)
                    out_name = "%s/%d.png" % (stem, e["id"])
                    with open(os.path.join(out_sprites_dir, out_name),
                              "wb") as f:
                        f.write(chunk)
                    dims = png_dims(chunk)
                    written.append({"entry": e["id"], "file": out_name,
                                    "width": dims[0], "height": dims[1],
                                    "bytes": len(chunk)})
                    continue
                # starts with PNG magic but does not end cleanly: fall
                # through to the embedded scan (may still hold a PNG)
            found = find_embedded_pngs(chunk)
            if found:
                os.makedirs(dest_dir, exist_ok=True)
                for n, (off, blob) in enumerate(found):
                    out_name = "%s/%d_embedded%d.png" % (stem, e["id"], n)
                    with open(os.path.join(out_sprites_dir, out_name),
                              "wb") as f:
                        f.write(blob)
                    dims = png_dims(blob)
                    embedded.append({"entry": e["id"], "offset_in_entry": off,
                                     "file": out_name, "width": dims[0],
                                     "height": dims[1], "bytes": len(blob)})
            else:
                skipped.append({"entry": e["id"], "size": e["size"],
                                "head_hex": chunk[:16].hex()})
        report[fname] = {"kind": "aggregate", "entries": info["count"],
                         "png_entries": len(written),
                         "embedded_pngs": len(embedded),
                         "non_png_entries": len(skipped),
                         "png_files": [w["file"] for w in written],
                         "embedded_files": [w["file"] for w in embedded],
                         "non_png": skipped}
        log("sprites: %s: %d entries, %d PNG + %d embedded, %d non-PNG"
            % (fname, info["count"], len(written), len(embedded),
               len(skipped)))
    return report


def build_audio(extracted, out_audio_dir, log):
    """Copy the 13 MIDI files byte-identical; verify MThd magic."""
    os.makedirs(out_audio_dir, exist_ok=True)
    files = []
    for fname in sorted(os.listdir(extracted)):
        if not fname.endswith(".mid"):
            continue
        data = open(os.path.join(extracted, fname), "rb").read()
        ok = data[:4] == b"MThd"
        shutil.copyfile(os.path.join(extracted, fname),
                        os.path.join(out_audio_dir, fname))
        files.append({"file": fname, "bytes": len(data), "mthd": ok})
        if not ok:
            log("WARNING: audio %s does NOT start with MThd" % fname)
    total = sum(f["bytes"] for f in files)
    log("audio: %d .mid files, %d bytes total, all MThd=%s"
        % (len(files), total, all(f["mthd"] for f in files)))
    return files


# ---------------------------------------------------------------------------
# Validation: every ID the code references vs what the data pack contains
# ---------------------------------------------------------------------------

INT_RE = re.compile(r"(?<![0-9A-Za-z_])(\d{6,10})(?![0-9A-Za-z_])")


def scan_code_ids(decompiled):
    """All integer literals in the decompile, classified by resource scheme.

    Returns dicts: lang_ids (entry -> files), agg_refs ((agg,entry) -> files),
    direct_files (hex file no -> files), remap_ids, other_ids.
    """
    lang_ids, agg_refs, direct_files = {}, {}, {}
    remap_ids, other_ids = set(), set()
    for fname in sorted(os.listdir(decompiled)):
        if not fname.endswith(".java"):
            continue
        text = open(os.path.join(decompiled, fname),
                    encoding="utf-8", errors="replace").read()
        for m in INT_RE.finditer(text):
            v = int(m.group(1))
            kind = decode_res_id(v)
            if kind[0] == "sentinel":
                continue  # explicit "no resource" marker, not a reference
            if kind[0] == "lang":
                lang_ids.setdefault(kind[1], set()).add(fname)
            elif kind[0] == "agg":
                agg_refs.setdefault((kind[1], kind[2]), set()).add(fname)
            elif kind[0] == "direct":
                direct_files.setdefault(kind[1], set()).add(fname)
            elif kind[0] == "remap":
                remap_ids.add(v)
            # 'other' values (small ints, sizes, etc.) are not resource ids
    return lang_ids, agg_refs, direct_files, remap_ids, other_ids


def validate(extracted, decompiled, data_dir, strings, sprite_report,
             audio_files, log):
    """Build the validation report (returned as a dict)."""
    rep = {"inputs": {}, "strings": {}, "aggregates": {}, "direct_files": {},
           "map": {}, "leaders": {}, "armies": {}, "sprites": {},
           "audio": {}, "todo": []}

    # --- parse every aggregate once -------------------------------------
    aggs = {}   # hex name -> parse info
    for fname in sorted(os.listdir(extracted)):
        if fname.endswith(".glu"):
            aggs[fname[:-4]] = parse_glu(os.path.join(extracted, fname))
    rep["inputs"]["glu_files"] = len(aggs)
    rep["inputs"]["valid_aggregates"] = sum(
        1 for i in aggs.values() if i.get("type") == "aggregate")
    rep["inputs"]["raw_png_files"] = sum(
        1 for i in aggs.values() if i.get("type") == "png")
    rep["inputs"]["raw_streams"] = sum(
        1 for i in aggs.values() if i.get("type") in ("raw", "too_small"))

    # --- string ids referenced by code ----------------------------------
    lang_ids, agg_refs, direct_files, remap_ids, _ = scan_code_ids(decompiled)
    lang_tables = {}
    for lang, agg_hex in LANG_AGG.items():
        info = aggs[agg_hex]
        data = open(os.path.join(extracted, agg_hex + ".glu"), "rb").read()
        table = {}
        for e in info["entries"]:
            raw = data[e["off"]:e["off"] + e["size"]]
            text, _ = decode_entry_text(raw)
            table[e["id"]] = text
        lang_tables[lang] = table
    missing_lang = {}
    for entry in sorted(lang_ids):
        missing = [lang for lang in LANG_AGG
                   if lang_tables[lang].get(entry) is None]
        if missing:
            # explain WHY it is missing: PNG data, or empty everywhere?
            png_in = []
            empty_in = []
            for lang, agg_hex in LANG_AGG.items():
                info = aggs[agg_hex]
                raw = get_entry(
                    open(os.path.join(extracted, agg_hex + ".glu"),
                         "rb").read(), info, entry)
                if raw is None:
                    continue
                if raw[:4] == b"\x89PNG":
                    png_in.append(lang)
                elif len(raw) == 0:
                    empty_in.append(lang)
            note = None
            if len(png_in) == len(LANG_AGG):
                note = ("holds a PNG image in every language aggregate "
                        "(not a string at all; extracted to "
                        "sprites/1/459.png, sprites/3/459.png, etc. — one "
                        "per language)")
            elif len(empty_in) == len(LANG_AGG):
                note = "empty (0 bytes) in every language — unused slot"
            elif entry == 310:
                note = ("English text is %r; only the Spanish table is "
                        "empty here" % lang_tables["en"].get(entry))
            missing_lang[entry] = {
                "missing_in": missing,
                "referenced_by": sorted(lang_ids[entry]),
                "note": note}
    rep["strings"] = {
        "distinct_lang_entries_referenced_by_code": len(lang_ids),
        "entries_missing_or_undecodable_in_at_least_one_language":
            len(missing_lang),
        "missing": missing_lang,
        "note": "An entry is 'missing' here if it is absent from the TOC "
                "or holds no decodable UTF-8 in that language. Empty "
                "entries (0 bytes) count as missing; they may be "
                "legitimately unused slots.",
    }
    log("validate strings: %d distinct lang entries referenced, %d missing "
        "somewhere" % (len(lang_ids), len(missing_lang)))

    # --- aggregate member refs ------------------------------------------
    missing_agg = {}
    for (agg_no, entry), files in sorted(agg_refs.items()):
        agg_hex = "%x" % agg_no
        info = aggs.get(agg_hex)
        if info is None or info.get("type") != "aggregate":
            missing_agg["%x:%d" % (agg_no, entry)] = {
                "reason": "aggregate file %s.glu missing or not a valid "
                          "aggregate" % agg_hex,
                "referenced_by": sorted(files)}
            continue
        ids = {e["id"] for e in info["entries"]}
        if entry not in ids:
            missing_agg["%x:%d" % (agg_no, entry)] = {
                "reason": "entry %d not in %s.glu TOC (%d entries)"
                          % (entry, agg_hex, len(ids)),
                "referenced_by": sorted(files)}
    rep["aggregates"] = {
        "distinct_agg_refs": len(agg_refs),
        "missing": missing_agg,
    }
    log("validate aggregates: %d distinct refs, %d missing"
        % (len(agg_refs), len(missing_agg)))

    # --- direct file refs ------------------------------------------------
    missing_direct = {}
    for file_no, files in sorted(direct_files.items()):
        fname = "%x.glu" % file_no
        if not os.path.exists(os.path.join(extracted, fname)):
            # direct ids may also name .mid files (0x0B type) — check both
            mid = "%x.mid" % file_no
            if not os.path.exists(os.path.join(extracted, mid)):
                missing_direct["%x" % file_no] = {
                    "reason": "neither %s nor %s exists in extracted/"
                              % (fname, mid),
                    "referenced_by": sorted(files)}
    rep["direct_files"] = {
        "distinct_direct_refs": len(direct_files),
        "missing": missing_direct,
        "remap_type_ids_seen": sorted(remap_ids),
        "remap_note": "0x06000000-type ids are remapped through dq[] at "
                      "runtime (INIT_DATA); they cannot be resolved "
                      "statically and are listed, not resolved.",
    }
    log("validate direct files: %d distinct refs, %d missing; %d remap ids"
        % (len(direct_files), len(missing_direct), len(remap_ids)))

    # --- map.json re-validation ------------------------------------------
    m = load_json(os.path.join(data_dir, "map.json"))
    terr = m["territories"]
    n_edges = sum(len(t["neighbors"]) for t in terr) // 2
    asym = []
    by_id = {t["id"]: t for t in terr}
    for t in terr:
        for nb in t["neighbors"]:
            if t["id"] not in by_id[nb]["neighbors"]:
                asym.append((t["id"], nb))
    cont_counts = {c["id"]: len(c["territories"]) for c in m["continents"]}
    rep["map"] = {
        "territories": len(terr), "edges": n_edges,
        "asymmetric_pairs": asym,
        "continent_sizes": cont_counts,
        "expected_continent_sizes": {0: 4, 1: 9, 2: 6, 3: 7, 4: 4, 5: 12},
        "markers_187": len(m["markers_187"]),
        "ok": (len(terr) == 42 and n_edges == 79 and not asym
               and cont_counts == {0: 4, 1: 9, 2: 6, 3: 7, 4: 4, 5: 12}),
    }
    log("validate map: %d territories, %d edges, %d asymmetric pairs"
        % (len(terr), n_edges, len(asym)))

    # --- leaders / armies -------------------------------------------------
    leaders = load_json(os.path.join(data_dir, "leaders.json"))
    armies = load_json(os.path.join(data_dir, "armies.json"))
    rep["leaders"] = {
        "count": len(leaders),
        "all_names_resolved_en": all(l["name"] for l in leaders),
        "portrait_files_exist": all(
            os.path.exists(os.path.join(data_dir, l["portrait"]["file"]))
            and os.path.exists(
                os.path.join(data_dir, l["portrait_standing"]["file"]))
            for l in leaders),
    }
    rep["armies"] = {
        "count": len(armies),
        "all_names_resolved_en": all(a["name"] for a in armies),
        "colors": "TODO — no RGB table in the decompile "
                  "(see armies.json color_note)",
    }

    # --- sprites / audio ---------------------------------------------------
    total_png = sum(r.get("png_entries", 0) + r.get("embedded_pngs", 0)
                    for r in sprite_report.values()
                    if r.get("kind") == "aggregate")
    total_png += sum(1 for r in sprite_report.values()
                     if r.get("kind") == "raw_png")
    non_png_total = sum(len(r.get("non_png", []))
                        for r in sprite_report.values())
    rep["sprites"] = {
        "png_files_extracted": total_png,
        "non_png_entries_left_unextracted": non_png_total,
        "per_file": {k: {"kind": v.get("kind"),
                         "png_entries": v.get("png_entries"),
                         "embedded_pngs": v.get("embedded_pngs"),
                         "non_png_entries": v.get("non_png_entries")}
                     for k, v in sprite_report.items()},
        "note": "Non-PNG entries are binary (sprite keyframes, tables, "
                "palettes, init data). They are inventoried in "
                "sprite_report below, not fabricated into PNGs.",
    }
    rep["audio"] = {
        "files": len(audio_files),
        "total_bytes": sum(f["bytes"] for f in audio_files),
        "all_mthd": all(f["mthd"] for f in audio_files),
    }
    rep["todo"] = [
        "Classify non-PNG aggregate entries (sprite keyframes vs tables) — "
        "needs the Glu sprite-system decode (28f.glu + sequential "
        "aggregates).",
        "Resolve the 0x06000000 remap ids through the dq[] table "
        "(INIT_DATA).",
        "Map string entries to their UI meaning (which entry is shown "
        "where) — only leaders/armies/objectives/territories/continents "
        "are mapped so far.",
        "Army colours (RGB) — no table in the decompile.",
        "Dice comparison + casualty rule; l.F / l.s flags; E label; "
        "d.java b/c AI tables; deck composition; starting units.",
        "Cheat 0 (h.q toggle) exact in-game effect; physical key mapping "
        "for all 3 cheat codes.",
        "Visual identity of the 56 map markers (sprite ids 6/5/10/7/9/8 "
        "and 21) — needs sprite decode.",
        "Continent label positions (fl[0..11]) — live in sprite data.",
    ]
    return rep


def render_validation_md(rep, sprite_report):
    """Render VALIDATION.md from the validation report dict."""
    L = []

    def add(s=""):
        L.append(s)

    add("# VALIDATION.md — Armies of War data pack (Fase 1)")
    add()
    add("Generated by `tools/glu2pack.py` from the user's own extracted JAR "
        "files. Re-run the converter to regenerate this file. Nothing here "
        "is a guess: every number below was computed from the inputs in "
        "this run.")
    add()
    add("## 1. Inputs")
    add()
    add("- `.glu` files: %d (%d valid aggregates, %d raw PNG files, "
        "%d raw streams)" % (rep["inputs"]["glu_files"],
                             rep["inputs"]["valid_aggregates"],
                             rep["inputs"]["raw_png_files"],
                             rep["inputs"]["raw_streams"]))
    add("- Source JAR: `%s` (SHA-256 `%s`)" % (JAR_NAME, JAR_SHA256))
    add()
    add("## 2. Strings — IDs referenced by code vs language tables")
    add()
    s = rep["strings"]
    add("- Distinct language entries referenced by the decompiled code: **%d**"
        % s["distinct_lang_entries_referenced_by_code"])
    add("- Entries missing or undecodable in at least one language: **%d**"
        % s["entries_missing_or_undecodable_in_at_least_one_language"])
    if s["missing"]:
        add()
        add("| Entry | Missing in | Referenced by | Note |")
        add("|---|---|---|---|")
        for entry, d in sorted(s["missing"].items()):
            add("| %s | %s | %s | %s |" % (entry, ", ".join(d["missing_in"]),
                                          ", ".join(d["referenced_by"]),
                                          d.get("note") or "-"))
    else:
        add("- None missing: every string id the code uses resolves in all "
            "7 languages.")
    add()
    add("Note: %s" % s["note"])
    add()
    add("## 3. Aggregate member references")
    add()
    a = rep["aggregates"]
    add("- Distinct (aggregate, entry) references in code: **%d**"
        % a["distinct_agg_refs"])
    add("- Missing: **%d**" % len(a["missing"]))
    for k, d in sorted(a["missing"].items()):
        add("  - `%s`: %s (referenced by %s)"
            % (k, d["reason"], ", ".join(d["referenced_by"])))
    add()
    add("## 4. Direct file references")
    add()
    d = rep["direct_files"]
    add("- Distinct direct file ids referenced: **%d**"
        % d["distinct_direct_refs"])
    add("- Missing files: **%d**" % len(d["missing"]))
    for k, dd in sorted(d["missing"].items()):
        add("  - `0x%s`: %s (referenced by %s)"
            % (k, dd["reason"], ", ".join(dd["referenced_by"])))
    add("- Remap-type ids seen (0x06000000, resolved via dq[] at runtime, "
        "not statically): %s" % (", ".join(str(x) for x in
                                           d["remap_type_ids_seen"]) or "none"))
    add()
    add("## 5. Map (re-validation of the Fase 0 map.json)")
    add()
    m = rep["map"]
    add("- Territories: %d (expected 42)" % m["territories"])
    add("- Edges: %d (expected 79)" % m["edges"])
    add("- Asymmetric neighbour pairs: %d (expected 0)" % len(m["asymmetric_pairs"]))
    add("- Continent sizes: %s (expected %s)"
        % (m["continent_sizes"], m["expected_continent_sizes"]))
    add("- Markers (187.glu): %d" % m["markers_187"])
    add("- **Map check: %s**" % ("PASS" if m["ok"] else "FAIL"))
    add()
    add("## 6. Leaders / armies")
    add()
    add("- Leaders: %d, all English names resolved: %s, portrait files "
        "exist: %s" % (rep["leaders"]["count"],
                       rep["leaders"]["all_names_resolved_en"],
                       rep["leaders"]["portrait_files_exist"]))
    add("- Armies: %d, all English names resolved: %s"
        % (rep["armies"]["count"],
           rep["armies"]["all_names_resolved_en"]))
    add("- Army colours: %s" % rep["armies"]["colors"])
    add()
    add("## 7. Sprites")
    add()
    sp = rep["sprites"]
    add("- PNG files extracted: **%d**" % sp["png_files_extracted"])
    add("- Non-PNG entries left unextracted (inventoried, not fabricated): "
        "**%d**" % sp["non_png_entries_left_unextracted"])
    add()
    add("| File | Kind | PNG entries | Embedded PNGs | Non-PNG entries |")
    add("|---|---|---|---|---|")
    for k in sorted(sp["per_file"]):
        v = sp["per_file"][k]
        add("| %s | %s | %s | %s | %s |"
            % (k, v["kind"], v.get("png_entries", "-"),
               v.get("embedded_pngs", "-"), v.get("non_png_entries", "-")))
    add()
    add("Non-PNG entries per file (entry id, size, first 16 bytes):")
    add()
    for fname in sorted(sprite_report):
        r = sprite_report[fname]
        if r.get("kind") == "aggregate" and r.get("non_png"):
            add("### %s (%d non-PNG entries)" % (fname, len(r["non_png"])))
            for e in r["non_png"]:
                add("- entry %s: %d bytes, head `%s`"
                    % (e["entry"], e["size"], e["head_hex"]))
            add()
    add("## 8. Audio")
    add()
    au = rep["audio"]
    add("- MIDI files: %d, total %d bytes, all start with `MThd`: %s"
        % (au["files"], au["total_bytes"], au["all_mthd"]))
    add()
    add("## 9. Still TODO (honest list)")
    add()
    for t in rep["todo"]:
        add("- %s" % t)
    add()
    return "\n".join(L) + "\n"


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    ap = argparse.ArgumentParser(
        description="Convert Armies of War extracted JAR files to an open "
                    "data pack (see module docstring).")
    ap.add_argument("--extracted", default=os.path.join(root, "extracted"))
    ap.add_argument("--decompiled", default=os.path.join(root, "decompiled"))
    ap.add_argument("--phase0-map", default=os.path.join(root, "map.json"))
    ap.add_argument("--out", default=os.path.join(root, "data"))
    ap.add_argument("--validation",
                    default=os.path.join(root, "VALIDATION.md"))
    args = ap.parse_args()

    logs = []

    def log(msg):
        print(msg)
        logs.append(msg)

    for d in (args.extracted, args.decompiled):
        if not os.path.isdir(d):
            raise SystemExit("missing input directory: %s" % d)
    if not os.path.isfile(args.phase0_map):
        raise SystemExit("missing Fase 0 map: %s" % args.phase0_map)

    out = args.out
    os.makedirs(out, exist_ok=True)
    sprites_dir = os.path.join(out, "sprites")
    audio_dir = os.path.join(out, "audio")
    os.makedirs(sprites_dir, exist_ok=True)
    os.makedirs(audio_dir, exist_ok=True)

    log("== glu2pack: %s -> %s" % (args.extracted, out))

    # 1. strings (needed by leaders/armies/rules)
    strings = build_strings(args.extracted, log)
    dump_json(os.path.join(out, "strings.json"), strings)

    # 2. leaders + portraits
    leaders = build_leaders(args.extracted, sprites_dir, strings, log)
    dump_json(os.path.join(out, "leaders.json"), leaders)

    # 3. armies
    armies = build_armies(strings, log)
    dump_json(os.path.join(out, "armies.json"), armies)

    # 4. map (Fase 0 file, copied verbatim via load/dump round-trip)
    phase0_map = load_json(args.phase0_map)
    dump_json(os.path.join(out, "map.json"), phase0_map)
    log("map: copied Fase 0 map.json (%d territories, %d continents)"
        % (len(phase0_map["territories"]), len(phase0_map["continents"])))

    # 5. sprites
    sprite_report = build_sprites(args.extracted, sprites_dir, log)

    # 6. audio
    audio_files = build_audio(args.extracted, audio_dir, log)

    # 7. rules + cheats
    rules = build_rules(strings, log)
    dump_json(os.path.join(out, "rules.json"), rules)
    cheats = build_cheats(log)
    dump_json(os.path.join(out, "cheats.json"), cheats)

    # 8. data README (provenance + do-not-publish note)
    with open(os.path.join(out, "README.md"), "w", encoding="utf-8") as f:
        f.write("# Armies of War — open data pack (generated)\n\n")
        f.write("Generated by `tools/glu2pack.py` from the user's own JAR "
                "(`%s`).\n\n" % JAR_NAME)
        f.write("This folder contains the game's original data (names, "
                "texts, sprites, music) extracted for the C++ rewrite. "
                "**Do not publish it and do not bundle it into any public "
                "repository** — the engine and the converter are public, "
                "the game data is not. Each user converts their own JAR.\n\n")
        f.write("Re-run the converter to regenerate this folder:\n\n")
        f.write("```\npython3 tools/glu2pack.py\n```\n")

    # 9. validation (needs the data pack on disk)
    rep = validate(args.extracted, args.decompiled, out, strings,
                   sprite_report, audio_files, log)
    with open(args.validation, "w", encoding="utf-8") as f:
        f.write(render_validation_md(rep, sprite_report))
    log("validation: wrote %s" % args.validation)

    # 10. summary
    total_png = sum(r.get("png_entries", 0) + r.get("embedded_pngs", 0)
                    for r in sprite_report.values()
                    if r.get("kind") == "aggregate")
    total_png += sum(1 for r in sprite_report.values()
                     if r.get("kind") == "raw_png")
    log("== done: %d JSON files, %d PNGs, %d MIDIs in %s"
        % (len([n for n in os.listdir(out) if n.endswith(".json")]),
           total_png, len(audio_files), out))
    log("   map check: %s; lang entries missing somewhere: %d; "
        "agg refs missing: %d; direct files missing: %d"
        % ("PASS" if rep["map"]["ok"] else "FAIL",
           rep["strings"]["entries_missing_or_undecodable_in_at_least_one_language"],
           len(rep["aggregates"]["missing"]),
           len(rep["direct_files"]["missing"])))


if __name__ == "__main__":
    main()
