"""DAT codec based on the local Archiv-Editor, extended for Shinyhelfer 0.6.3."""
from dataclasses import dataclass
from datetime import datetime, timedelta
import json
from pathlib import Path
import re
import struct
from hashlib import sha256

CATALOG = json.loads(Path(__file__).with_name("catalog.json").read_text(encoding="utf-8"))
SPECIES = CATALOG["species"]
WARP = set(CATALOG["warp"])
GIFTS = {int(k): v for k, v in CATALOG["gifts"].items()}
STATIC = {(3 << 16) | ((32 + i) << 10) | int(species): place
          for i, (species, place) in enumerate(CATALOG["static"])}
STATIC[(3 << 16) | (45 << 10) | 806] = "WALD VON PONI"
STATIC[(3 << 16) | (52 << 10) | 791] = "MAHALO-BERGPFAD"
EDITIONS = ("Unbekannt", "Ultra Sonne", "Ultra Mond")
GENDERS = ("Unbekannt", "Männlich", "Weiblich", "Geschlechtslos")
# Nationaldex 1–807, gender_rate -1, 0 und 8.
# https://github.com/PokeAPI/pokeapi/blob/master/data/v2/csv/pokemon_species.csv
GENDERLESS = {
    81, 82, 100, 101, 120, 121, 132, 137, 144, 145, 146, 150, 151, 201, 233,
    243, 244, 245, 249, 250, 251, 292, 337, 338, 343, 344, 374, 375, 376, 377,
    378, 379, 382, 383, 384, 385, 386, 436, 437, 462, 474, 479, 480, 481, 482,
    483, 484, 486, 487, 489, 490, 491, 492, 493, 494, 599, 600, 601, 615, 622,
    623, 638, 639, 640, 643, 644, 646, 647, 648, 649, 703, 716, 717, 718, 719,
    720, 721, 772, 773, 774, 781, 785, 786, 787, 788, 789, 790, 791, 792, 793,
    794, 795, 796, 797, 798, 799, 800, 801, 802, 803, 804, 805, 806, 807,
}
MALE_ONLY = {
    32, 33, 34, 106, 107, 128, 236, 237, 313, 381, 414, 475, 538, 539, 627,
    628, 641, 642, 645,
}
FEMALE_ONLY = {
    29, 30, 31, 113, 115, 124, 238, 241, 242, 314, 380, 413, 416, 440, 478,
    488, 548, 549, 629, 630, 669, 670, 671, 758, 761, 762, 763,
}
METHODS = ("Legende", "Ultrabestie", "Wild", "SOS", "Static", "Starter", "Geschenke")
TITLE_DIRS = ("", "00040000001B5000", "00040000001B5100")
LIMITS = (0xfffff, 0xffffffff, 16383, 3, 0xffffff, 1, 0xffffffff, 0xffffffffffffffff, 2)
EPOCH = datetime(1900, 1, 1)
TYPED_HEADER = struct.pack("<4I", 0x35464e53, 96, 0, 0x4d554c54)
SNF6_HEADER = struct.pack("<4I", 0x36464e53, 100, 0, 0x4d554c54)
OPTIONAL = ("encounters", "balls", "multi", "phase", "date", "clock")
LOCATION_HEADER = struct.pack("<4I", 0x34464e53, 88, 0, 0x4d554c54)
HEADER = struct.pack("<4I", 0x33464e53, 80, 0, 0x4d554c54)
OLD_HEADER = struct.pack("<4I", 0x32464e53, 24, 0, 0x4d554c54)
ZONES = {int(ed): {int(zone): name for zone, name in rows.items()}
         for ed, rows in CATALOG["zones"].items()}
BASIC = 0x31464e53
MASK = 0xffffffff


def method(key):
    species = key & 1023
    kind = (key >> 16) & 3
    if kind == 0:
        return "Ultrabestie" if 793 <= species <= 799 else "Legende"
    if kind == 1:
        return "SOS"
    if kind == 2:
        return "Starter" if species in (722, 725, 728) else "Geschenke"
    return "Static" if key & 0x8000 else "Wild"


def gender_options(key):
    """Return whether the target is selectable and the allowed find gender codes."""
    species = key & 1023
    kind = method(key)
    if species in GENDERLESS:
        return False, (3,)
    if species in MALE_ONLY:
        return False, (0, 1)
    if species in FEMALE_ONLY or (kind == "Static" and species == 592):
        return False, (0, 2)
    if kind == "Geschenke" and (key & 65535) == 2073:
        return False, (0, 1)
    selectable = species in CATALOG["gender"]
    return selectable, (0, 1, 2)


def name(key):
    species, form = key & 1023, (key >> 10) & 63
    base = SPECIES[species]
    if method(key) == "Static":
        return base
    if method(key) in ("Geschenke", "Starter"):
        return GIFTS[key & 65535]
    if form == 1 and species in CATALOG["alola"]:
        return "ALOLA-" + base
    if species == 25 and form == 7:
        return "CAP-PIKACHU"
    forms = {744: ("", "TEMPOMACHER"), 422: ("WESTFORM", "OSTFORM"),
             423: ("WESTFORM", "OSTFORM"), 718: ("50%", "10%"),
             745: ("TAGFORM", "NACHTFORM", "ZWIELICHTFORM"),
             741: ("ROT", "GELB", "ROSA", "VIOLETT"),
             710: ("M", "S", "L", "XL"), 711: ("M", "S", "L", "XL")}
    if species in (669, 670, 671):
        forms[species] = ("ROT", "GELB", "ORANGE", "BLAU", "WEISS")
        if species == 670:
            forms[species] += ("EWIGE BLUETE",)
    variants = forms.get(species, ())
    suffix = variants[form] if form < len(variants) else (f"FORM {form}" if form else "")
    return (base + " " + suffix).strip()


def display(text):
    if text in ("AERODACTYL", "HO-OH"):
        return text.title()
    return text.replace("AE", "Ä").replace("OE", "Ö").replace("UE", "Ü").title()


def target_label(key):
    label = display(name(key))
    if method(key) == "Static":
        label += " · " + display(STATIC[key & 0x3ffff])
    return label


def choices():
    keys = list(WARP) + list(STATIC) + [(2 << 16) | key for key in GIFTS]
    keys.extend((3 << 16) | key for key in CATALOG["wild"])
    keys.extend((1 << 16) | species for species in range(1, len(SPECIES)))
    keys.extend((1 << 16) | 1024 | species for species in CATALOG["alola"])
    result = {kind: {} for kind in METHODS}
    for key in sorted(keys, key=target_label):
        result[method(key)][target_label(key)] = key
    return result


def date_text(value):
    if not 2208988800000 <= value <= 6311433600000:
        return ""
    return (EPOCH + timedelta(milliseconds=value)).strftime("%d.%m.%Y %H:%M")


def timestamp(text):
    if not text.strip():
        return 0
    date = datetime.strptime(text.strip(), "%d.%m.%Y %H:%M")
    value = int((date - EPOCH).total_seconds()) * 1000
    if not date_text(value):
        raise ValueError("Das Datum muss zwischen 2000 und 2100 liegen.")
    return value


def parse_time(date, clock):
    if not date and not clock:
        return 0, frozenset()
    # The mask distinguishes a missing component from a real midnight.
    missing = frozenset(name for name, value in (("date", date), ("clock", clock)) if not value)
    text = f"{date or '01.01.2000'} {clock or '00:00'}"
    value = timestamp(text)
    if date_text(value) != text:
        raise ValueError("Bitte Datum als TT.MM.JJJJ und Uhrzeit als HH:MM eingeben.")
    return value, missing


@dataclass(frozen=True)
class Find:
    id: str
    key: int
    encounters: int
    balls: int
    gender: int
    phase: int
    has_multi: int
    multi: int
    time: int
    edition: int
    device: str
    zone: int = 0
    random: bool = False
    unknown: frozenset = frozenset()

    @property
    def is_phase(self):
        return bool(self.phase or "phase" in self.unknown)

    @property
    def date_parts(self):
        date, _, clock = date_text(self.time).partition(" ")
        return ("" if "date" in self.unknown else date, "" if "clock" in self.unknown else clock)

    @property
    def flags(self):
        return sum(1 << i for i, name in enumerate(OPTIONAL) if name in self.unknown)

    @property
    def location(self):
        return ZONES.get(self.edition, {}).get(self.zone, "")

    def validate(self):
        if not re.fullmatch(r"[a-fA-F0-9]{32}", self.id) or not int(self.id, 16):
            raise ValueError("Ungültige Fund-ID.")
        values = (self.key, self.encounters, self.balls, self.gender, self.phase,
                  self.has_multi, self.multi, self.time, self.edition)
        if any(not 0 <= v <= limit for v, limit in zip(values, LIMITS)):
            raise ValueError("Ein Zahlenwert liegt außerhalb des zulässigen Bereichs.")
        if self.zone and not self.location:
            raise ValueError("Ungültiger Fundort für diese Edition.")
        if not self.has_multi and self.multi:
            raise ValueError("Multi-Begegnungen benötigen einen Multi-Zähler.")
        if not self.unknown <= set(OPTIONAL) or any(
                getattr(self, name) for name in self.unknown if name not in ("date", "clock")):
            raise ValueError("Ungültige Kennzeichnung unbekannter Werte.")
        if ("multi" in self.unknown and not self.has_multi) or (
                self.random and self.unknown & {"encounters", "multi", "phase"}):
            raise ValueError("Unbekannter Wert passt nicht zum Fundtyp.")
        if self.unknown & {"date", "clock"}:
            if not date_text(self.time) or {"date", "clock"} <= self.unknown:
                raise ValueError("Ungültige Zeitangabe.")
        if self.device == "-" or self.device != self.device.strip() or not re.fullmatch(r"[a-zA-Z0-9_ -]{0,23}", self.device):
            raise ValueError("Gerätename: maximal 23 Zeichen, auch Leerzeichen zwischen Wörtern.")
        species, form = self.key & 1023, (self.key >> 10) & 63
        kind = method(self.key)
        if not 1 <= species < len(SPECIES):
            raise ValueError("Ungültige Pokémon-Art.")
        if self.random and (self.phase or self.has_multi or self.encounters or self.multi
                            or self.key >> 18 or kind in ("Geschenke", "Starter")):
            raise ValueError("Ungültige Angaben zum Zufallsfund.")
        if self.is_phase:
            if kind not in ("SOS", "Wild"):
                raise ValueError("Phasen-Shinys sind nur bei SOS und Wild möglich.")
            return self
        if self.key >> 18 and (self.key >> 18 == 3 or not gender_options(self.key)[0]):
            raise ValueError("Ungültige Geschlechtswahl für das Jagdziel.")
        if kind in ("Legende", "Ultrabestie") and (form or species not in WARP):
            raise ValueError("Ungültiges Ultrapforten-Ziel.")
        if kind in ("Starter", "Geschenke") and (self.key & 65535) not in GIFTS:
            raise ValueError("Ungültiges Geschenk.")
        if kind == "Static" and (self.key & 0x3ffff) not in STATIC:
            raise ValueError("Ungültige statische Begegnung.")
        if kind == "Wild" and (species in WARP or species in (718, 772, 773)
                               or 785 <= species <= 792 or 800 <= species <= 807):
            raise ValueError("Ungültiges Wildziel.")
        return self

def hash_record(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & MASK
    return value


def checks(magic, packed, count, multi):
    basic = (((magic ^ packed) * 16777619) & MASK) ^ count
    return basic, (((multi * 16777619) & MASK) ^ basic ^ 0x4d554c54) | 1


def decode_dat(data, legacy_source=""):
    if data.startswith(SNF6_HEADER):
        size, data = 100, data[16:]
    elif data.startswith(TYPED_HEADER):
        size, data = 96, data[16:]
    elif data.startswith(LOCATION_HEADER):
        size, data = 88, data[16:]
    elif data.startswith(HEADER):
        size, data = 80, data[16:]
    elif data.startswith(OLD_HEADER):
        size, data = 24, data[16:]
    else:
        size = 16
    if len(data) % size:
        raise ValueError("Die Archivdatei enthält einen unvollständigen Datensatz.")
    result = []
    for pos in range(0, len(data), size):
        block = data[pos:pos + size]
        magic, packed, count, check = struct.unpack_from("<4I", block)
        ext = magic != BASIC
        if ext and magic >> 28 != 10:
            raise ValueError(f"Unbekanntes Format bei Fund {pos // size + 1}.")
        multi, flag = struct.unpack_from("<2I", block, 16) if size >= 24 else (0, 0)
        first, second = checks(magic, packed, count, multi)
        if check != first or (flag and flag != second) or (multi and not flag):
            raise ValueError(f"Ungültige Prüfsumme bei Fund {pos // size + 1}.")
        uid, time, edition, device = "", 0, 0, ""
        if size < 80:
            if not legacy_source:
                raise ValueError("Für dieses alte Archiv ist die Gerätezuordnung erforderlich.")
            uid = sha256(legacy_source.encode() + struct.pack("<Q", pos) + block).hexdigest()[:32]
        zone = 0
        random = False
        unknown = frozenset()
        if size >= 96:
            kind = struct.unpack_from("<I", block, 88)[0]
            check_kind = struct.unpack_from("<I", block, size - 4)[0]
            if kind not in (0, 1) or hash_record(block[:-4]) != check_kind:
                raise ValueError(f"Fehlerhafter Fundtyp bei Fund {pos // size + 1}.")
            random = bool(kind)
            if size == 100:
                flags = struct.unpack_from("<I", block, 92)[0]
                if flags >= 1 << len(OPTIONAL):
                    raise ValueError("Unbekannte Archivfelder.")
                unknown = frozenset(name for i, name in enumerate(OPTIONAL) if flags & (1 << i))
        if size >= 88:
            zone, check_zone = struct.unpack_from("<II", block, 80)
            if hash_record(block[:84]) != check_zone:
                raise ValueError(f"Fehlerhafter Fundort bei Fund {pos // size + 1}.")
        if size >= 80:
            if hash_record(block[:76]) != struct.unpack_from("<I", block, 76)[0]:
                raise ValueError(f"Fehlerhafte Metadaten bei Fund {pos // size + 1}.")
            uid = "".join(f"{word:08x}" for word in struct.unpack_from("<4I", block, 24))
            time, edition, raw = struct.unpack_from("<QI24s", block, 40)
            if b"\0" not in raw:
                raise ValueError("Ungültiger Gerätename.")
            device = raw.split(b"\0", 1)[0].decode("ascii")
        key = (packed & 0x3ffff) | (((magic >> 24) & 3) << 18 if ext else 0)
        result.append(Find(uid, key, count, packed >> 18, (magic >> 26) & 3 if ext else 0,
                           magic & 0xffffff if ext else 0, int(bool(flag)), multi,
                           time, edition, device, zone, random, unknown).validate())
    if len({find.id for find in result}) != len(result):
        raise ValueError("Die Datei enthält doppelte Fund-IDs.")
    return result


def encode_dat(finds, typed=False):
    extended = any(find.unknown for find in finds)
    typed = extended or typed or any(find.random for find in finds)
    data = bytearray(SNF6_HEADER if extended else TYPED_HEADER if typed else LOCATION_HEADER)
    for find in finds:
        find.validate()
        target_gender = find.key >> 18
        magic = BASIC
        if target_gender or find.gender or find.phase:
            magic = 0xa0000000 | (find.gender << 26) | (target_gender << 24) | find.phase
        packed = (find.key & 0x3ffff) | (find.balls << 18)
        check, multi_check = checks(magic, packed, find.encounters, find.multi)
        uid = [int(find.id[i:i + 8], 16) for i in range(0, 32, 8)]
        block = struct.pack("<10IQI24s", magic, packed, find.encounters, check,
                            find.multi, multi_check if find.has_multi else 0,
                            *uid, find.time, find.edition, find.device.encode("ascii"))
        data.extend(block)
        data.extend(struct.pack("<I", hash_record(block)))
        data.extend(struct.pack("<I", find.zone))
        data.extend(struct.pack("<I", hash_record(data[-84:])))
        if typed:
            data.extend(struct.pack("<I", int(find.random)))
            if extended:
                data.extend(struct.pack("<I", find.flags))
            length = 96 if extended else 92
            data.extend(struct.pack("<I", hash_record(data[-length:])))
    return bytes(data)


def encode_txt(finds):
    lines = ["SH-MANAGER-ARCHIV-1", "ID|Ziel|Begegnungen|Baelle|Geschlecht|Phase|Multi|Datum|Uhrzeit|Edition|Gerät|Ort|Zufallsfund"]
    for find in finds:
        def display_value(name):
            return "Unbekannt" if name in find.unknown else str(getattr(find, name))

        date, clock = find.date_parts
        lines.append("|".join((find.id, str(find.key), display_value("encounters"), display_value("balls"),
                               str(find.gender), display_value("phase"), display_value("multi") if find.has_multi else "-",
                               date or "Unbekannt", clock or "Unbekannt", str(find.edition), find.device,
                               str(find.zone), str(int(find.random)))))
    return "\n".join(lines) + "\n"


def plugin_txt(finds):
    """The game reads FUND lines and requires a description before each one."""
    lines = ["SHINYHELFER-ARCHIV-6", "USUM - Shinyhelfer", "", "Archiv"]
    for find in finds:
        find.validate()
        description = f"{method(find.key)}: {target_label(find.key)}"
        description += " | Zufallsfund" if find.random else " | Begegnungen: " + (
            "Unbekannt" if "encounters" in find.unknown else str(find.encounters))
        if find.has_multi:
            description += " | Multi-Begegnungen: " + ("Unbekannt" if "multi" in find.unknown else str(find.multi))
        description += " | Geworfene Baelle: " + ("Unbekannt" if "balls" in find.unknown else str(find.balls))
        if find.is_phase:
            description += " | Phasen-Shiny: Phase " + ("Unbekannt" if "phase" in find.unknown else str(find.phase))
        date, clock = find.date_parts
        if date:
            description += " | Datum: " + date
        if clock:
            description += " | Uhrzeit: " + clock
        if find.location:
            description += " | Fundort: " + display(find.location)
        fields = (find.id, find.key, find.encounters, find.balls, find.gender, find.phase, find.has_multi,
                  find.multi, find.time, find.edition, find.device or "-", find.zone, int(find.random), find.flags)
        lines.extend([description, "FUND|" + "|".join(map(str, fields))])
    if len(lines) == 4:
        lines.append("Keine Funde")
    lines.append("ENDE-FUNDE")
    return "\r\n".join(lines) + "\r\n"


def read_plugin_txt(lines):
    version = int(lines[0][-1])
    start = lines.index("Archiv") + 1
    end = lines.index("ENDE-FUNDE", start)
    finds = {}
    pending = False
    for line in lines[start:end]:
        if line == "Keine Funde" and end == start + 1:
            continue
        if not pending:
            if " | Begegnungen: " not in line and " | Zufallsfund | " not in line:
                raise ValueError("Ungültige Fundbeschreibung.")
            pending = True
            continue
        fields = line.split("|")
        if len(fields) != version + 9 or fields[0] != "FUND" or fields[1] in finds:
            raise ValueError("Ungültiger oder doppelter Fund.")
        mask = int(fields[14]) if version == 6 else 0
        if not 0 <= mask < 64 or (version >= 5 and fields[13] not in ("0", "1")):
            raise ValueError("Ungültige Fundangaben.")
        unknown = frozenset(name for i, name in enumerate(OPTIONAL) if mask & (1 << i))
        find = Find(fields[1], *map(int, fields[2:11]), "" if fields[11] == "-" else fields[11],
                    int(fields[12]), version >= 5 and fields[13] == "1", unknown).validate()
        finds[find.id] = find
        pending = False
    if pending:
        raise ValueError("Unvollständiger Fund.")
    return finds


def decode_txt(text):
    lines = text.splitlines()
    if lines and lines[0] in ("SHINYHELFER-ARCHIV-4", "SHINYHELFER-ARCHIV-5", "SHINYHELFER-ARCHIV-6"):
        return read_plugin_txt(lines)
    if len(lines) < 2 or lines[0] != "SH-MANAGER-ARCHIV-1" or not lines[1].startswith("ID|Ziel|"):
        raise ValueError("Bitte eine TXT-Fassung des Manager-Gesamtarchivs wählen.")
    finds = {}
    for line in lines[2:]:
        uid, key, count, balls, gender, phase, multi, date, clock, edition, device, zone, random = line.split("|")
        if uid in finds or random not in ("0", "1"):
            raise ValueError("Doppelte Fund-ID oder ungültiger Fundtyp.")
        time, missing = parse_time("" if date == "Unbekannt" else date, "" if clock == "Unbekannt" else clock)
        unknown = set(missing)
        def number(name, value):
            if value == "Unbekannt":
                unknown.add(name)
                return 0
            return int(value)

        finds[uid] = Find(uid, int(key), number("encounters", count), number("balls", balls),
                          int(gender), number("phase", phase), int(multi != "-"),
                          number("multi", multi) if multi != "-" else 0, time, int(edition),
                          device, int(zone), random == "1", frozenset(unknown)).validate()
    return finds
