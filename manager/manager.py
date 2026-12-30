"""Portable card backups, plugin updates and archive verification."""
from dataclasses import dataclass, replace
from datetime import datetime
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
import re
from pathlib import Path
import struct
import stat
import tempfile
from zipfile import ZipFile

import archive as arc

EDITIONS = {"US": arc.TITLE_DIRS[1], "UM": arc.TITLE_DIRS[2]}
SLOTS = range(1, 7)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def stamp():
    return datetime.now().strftime("%Y-%m-%d_%H-%M-%S-%f")


def save_bytes(path, data):
    """Write in the destination directory, verify, then replace in one step."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".shiny-", delete=False) as out:
        temporary = Path(out.name)
        try:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
        except BaseException:
            out.close()
            temporary.unlink(missing_ok=True)
            raise
    try:
        if temporary.read_bytes() != data:
            raise OSError(f"Prüfung fehlgeschlagen: {path}")
        os.replace(temporary, path)
        if path.read_bytes() != data:
            raise OSError(f"Lesefehler: {path}")
    finally:
        temporary.unlink(missing_ok=True)


def save_json(path, value):
    save_bytes(path, json.dumps(value, ensure_ascii=False, indent=2).encode("utf-8"))


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


@dataclass(frozen=True)
class Release:
    path: Path
    version: str
    plugin: bytes

    @classmethod
    def load(cls, path):
        path = Path(path)
        with ZipFile(path) as package:
            binaries = []
            for title in EDITIONS.values():
                name = f"luma/plugins/{title}/USUM.3gx"
                matches = [item for item in package.infolist() if item.filename.lower() == name.lower()]
                if len(matches) != 1 or not 256 <= matches[0].file_size <= 8 * 1024 * 1024:
                    raise ValueError(f"Fehlende oder ungültige Plugin-Datei: {name}")
                binaries.append(package.read(matches[0]))
        binary = binaries[0]
        if binary != binaries[1] or binary[:8] != b"3GX$0002" or b"USUM - Shinyhelfer\0" not in binary[:1024]:
            raise ValueError("Die ZIP muss dasselbe Shinyhelfer-Plugin für US und UM enthalten.")
        count, start = struct.unpack_from("<II", binary, 128)
        if count != 2 or start + count * 4 > len(binary):
            raise ValueError("Ungültige Titelliste im Plugin.")
        if set(struct.unpack_from("<II", binary, start)) != {int(title[-8:], 16) for title in EDITIONS.values()}:
            raise ValueError("Das Plugin ist nicht für beide Editionen bestimmt.")
        code, rodata, data, size_code, size_rodata, size_data = struct.unpack_from("<6I", binary, 88)
        symbols, table, names = struct.unpack_from("<3I", binary, 136)
        if (code + size_code != rodata or rodata + size_rodata != data or data + size_data != table
                or table + 12 * symbols != names or names >= len(binary) or binary[-1] != 0):
            raise ValueError("Unvollständige Plugin-Datei.")
        version = current_version(binary)
        summary = b"Testfassung " + version.encode() + b"\0"
        if summary not in binary[:1024]:
            raise ValueError("Versionsangabe im Plugin stimmt nicht überein.")
        archive_formats(binary)
        return cls(path, version, binary)


def volume_id(root):
    root = Path(root).resolve()
    if root != Path(root.anchor):
        return "folder:" + str(root).casefold()
    serial = wintypes.DWORD()
    api = ctypes.WinDLL("kernel32", use_last_error=True)
    if not api.GetVolumeInformationW(str(root), None, 0, ctypes.byref(serial), None, None, None, 0):
        raise ctypes.WinError(ctypes.get_last_error())
    if not serial.value:
        raise ValueError("Diese Karte besitzt keine eindeutige Volumenkennung.")
    return f"{serial.value:08X}"


def luma_ready(root):
    folder = root / "luma"
    if not present(folder, directory=True):
        return False
    for name, signature in (("config.ini", b"[meta]"), ("config.bin", b"CONF")):
        path = folder / name
        if present(path):
            with path.open("rb") as stream:
                if signature in stream.read(4096):
                    return True
    boot = root / "boot.firm"
    if present(boot):
        with boot.open("rb") as stream:
            return stream.read(4) == b"FIRM" and b"Luma3DS" in stream.read(4 * 1024 * 1024)
    return False


def check_card(root, identity):
    if volume_id(root) != identity:
        raise ValueError("SD-Karte gewechselt. Bitte das ursprüngliche Gerät prüfen.")
    if not luma_ready(root):
        raise ValueError("Nur SD-Karten mit installiertem Luma3DS werden unterstützt.")


def cards():
    api = ctypes.WinDLL("kernel32", use_last_error=True)
    mask = api.GetLogicalDrives()
    for i in range(2, 26):
        if not mask & (1 << i):
            continue
        root = Path(chr(ord("A") + i) + ":\\")
        if api.GetDriveTypeW(str(root)) not in (2, 3):
            continue
        try:
            if luma_ready(root):
                yield root
        except OSError as exc:
            # Empty readers can keep a drive letter while the media is absent.
            # Ignore only transient storage errors for this drive, not errors
            # while reading a backup or writing to a selected SD card.
            if getattr(exc, "winerror", None) not in (2, 3, 15, 21, 1112, 1167):
                raise


def titles(root):
    return {ed: root / "luma" / "plugins" / title for ed, title in EDITIONS.items()}


def present(path, directory=False):
    """Only a genuinely absent path counts as missing. I/O errors must propagate."""
    try:
        mode = path.stat().st_mode
    except FileNotFoundError:
        return False
    if not (stat.S_ISDIR(mode) if directory else stat.S_ISREG(mode)):
        raise ValueError(f"Unerwarteter Dateityp: {path}")
    return True


def archive_path(folder):
    base = folder / "Shinyhelfer"
    for path in (base / "Archiv" / "archiv.dat", base / "archiv.dat", folder / "archiv.dat"):
        if present(path):
            return path
    return None


def probe_card(root, identity):
    """Read-only check. Missing title folders are valid on a fresh card."""
    if volume_id(root) != identity:
        raise OSError("SD-Karte wird neu erkannt.")
    if not luma_ready(root):
        raise OSError("Luma3DS noch nicht verfügbar.")
    for folder in (root / "luma", root / "luma" / "plugins", *titles(root).values()):
        if present(folder, directory=True):
            with os.scandir(folder) as entries:
                list(entries)
            for subfolder in (folder / "Shinyhelfer", folder / "Shinyhelfer" / "Archiv"):
                if present(subfolder, directory=True):
                    with os.scandir(subfolder) as entries:
                        list(entries)
    paths = []
    for folder in titles(root).values():
        for path in (folder / "USUM.3gx", archive_path(folder)):
            if path is not None and present(path):
                with path.open("rb") as stream:
                    stream.read(16)
                    paths.append((path, os.fstat(stream.fileno()).st_size))
    if volume_id(root) != identity:
        raise OSError("SD-Karte wird neu erkannt.")
    return root, identity, tuple(paths)


def current_version(plugin):
    if not plugin or plugin[:8] != b"3GX$0002" or b"Shinyhelfer" not in plugin[:1024]:
        return "–" if plugin is None else "Fremd"
    base = f"{plugin[11]}.{plugin[10]}"
    return f"{base}.{plugin[9]}" if plugin[9] or base != "0.6" else base


DAT_HEADERS = {"SNF2": arc.OLD_HEADER, "SNF3": arc.HEADER, "SNF4": arc.LOCATION_HEADER,
               "SNF5": arc.TYPED_HEADER, "SNF6": arc.SNF6_HEADER}
FORMAT_FIELDS = ("DAT-R", "DAT-W", "TXT-R", "TXT-W")


def archive_formats(plugin):
    """Read the 3GX description, keeping the allowlist only for legacy releases."""
    version = current_version(plugin)
    if version in ("Fremd", "–"):
        raise ValueError("Kein gültiges Shinyhelfer-Plugin.")
    length, offset = struct.unpack_from("<II", plugin, 40)
    end = offset + length
    if offset < 148 or not length or end > min(len(plugin), 1024) or plugin[end-1] != 0:
        raise ValueError("Ungültige 3GX-Beschreibung.")
    description = plugin[offset:end-1]
    if b"SHFMT" not in description:
        if version not in ("0.6.3", "0.6.4", "0.6.5", "0.6.2", "0.6.1", "0.6", "0.5.9"):
            raise ValueError(f"Shinyhelfer {version} hat keine geprüften Formatangaben.")
        supported = {"SNF4"}
        if version in ("0.6.1", "0.6.2", "0.6.3", "0.6.4", "0.6.5"):
            supported.add("SNF5")
        if version in ("0.6.3", "0.6.4", "0.6.5"):
            supported.add("SNF6")
        formats = {"DAT-R": supported | {"SNF2", "SNF3"}, "DAT-W": supported,
                   "TXT-R": {name[-1] for name in supported} | {"3"},
                   "TXT-W": {name[-1] for name in supported}}
    else:
        parts = description.decode("ascii").split(";")
        if len(parts) != 6 or parts[0] != "SHFMT1" or parts[-1] != "END":
            raise ValueError("Unbekannte oder unvollständige Formatangaben in der 3GX.")
        formats = {}
        for field, part in zip(FORMAT_FIELDS, parts[1:-1]):
            name, sep, values = part.partition("=")
            items = values.split(",")
            allowed = DAT_HEADERS.keys() if field.startswith("DAT") else {"3", "4", "5", "6"}
            if name != field or not sep or len(set(items)) != len(items) or not set(items) <= allowed:
                raise ValueError(f"Ungültige Formatangaben für {field}.")
            formats[field] = set(items)
        for kind in ("DAT", "TXT"):
            if not formats[kind+"-W"] <= formats[kind+"-R"]:
                raise ValueError(f"Widersprüchliche Lese- und Schreibangaben für {kind}.")
    for name in formats["DAT-R"]:
        if DAT_HEADERS[name] not in plugin:
            raise ValueError(f"Die 3GX enthält die angegebene Kennung {name} nicht.")
    for name in formats["TXT-R"]:
        if f"SHINYHELFER-ARCHIV-{name}".encode() not in plugin:
            raise ValueError(f"Die 3GX enthält die angegebene TXT-Kennung {name} nicht.")
    return formats


def require_archive_format(plugin, data, *, writing):
    formats = archive_formats(plugin)
    name = next((name for name, header in DAT_HEADERS.items() if data.startswith(header)), None)
    if name is None and not writing and (not data or data[:4] == b"SNF1"):
        return
    if name is None or name not in formats["DAT-R"] or (writing and name not in formats["DAT-W"]):
        raise ValueError(f"Shinyhelfer {current_version(plugin)} unterstützt "
                         f"{name or 'dieses Archivformat'} nicht zum "
                         f"{'Lesen und Schreiben' if writing else 'Lesen'}.")


def valid_name(name):
    if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_ -]{1,23}", name) or name.strip() != name or name == "-":
        raise ValueError("Gerätename: 1 bis 23 Buchstaben, Ziffern, Bindestriche, Unterstriche oder Leerzeichen zwischen Wörtern.")
    return name


def name_paths(root):
    return {ed: folder / "Shinyhelfer" / "Einstellungen" / "geraet.txt" for ed, folder in titles(root).items()}


def card_names(root, identity):
    check_card(root, identity)
    values = {}
    for ed, path in name_paths(root).items():
        name = ""
        for candidate in (path, path.parents[1] / "geraet.txt", path.parents[1] / "Sicherungen" / "geraet.bak"):
            if present(candidate):
                name = candidate.read_bytes().decode("ascii")
                if name:
                    valid_name(name)
                break
        values[ed] = name
    return values


def sync_names(root, identity, name, snapshot, confirm):
    """Fill empty settings. Never overwrite another name without approval."""
    valid_name(name)
    current = card_names(root, identity)
    different = {ed: value for ed, value in current.items() if value and value != name}
    replace_names = bool(different and confirm and confirm(current, name))
    paths = name_paths(root)
    targets = {ed: path for ed, path in paths.items() if not current[ed] or (ed in different and replace_names)}
    original = {ed: path.read_bytes() if present(path) else None for ed, path in targets.items()}
    for ed, raw in original.items():
        if raw is not None:
            save_bytes(snapshot / ed / "geraet.txt", raw)
        elif current[ed]:
            save_bytes(snapshot / ed / "geraet.txt", current[ed].encode("ascii"))
    changed = []
    try:
        for ed, path in targets.items():
            check_card(root, identity)
            if (path.read_bytes() if present(path) else None) != original[ed]:
                raise ValueError("Der Gerätename wurde inzwischen geändert.")
            changed.append(ed)
            save_bytes(path, name.encode("ascii"))
        expected = {**current, **dict.fromkeys(targets, name)}
        if card_names(root, identity) != expected:
            raise OSError("Die Prüfung der Gerätenamen ist fehlgeschlagen.")
        return expected
    except Exception as exc:
        try:
            for ed in reversed(changed):
                check_card(root, identity)
                if original[ed] is None:
                    paths[ed].unlink(missing_ok=True)
                else:
                    save_bytes(paths[ed], original[ed])
        except Exception as recovery:
            raise OSError(f"Gerätenamen prüfen. Sicherung: {snapshot}\n{recovery}") from exc
        raise


class Store:
    def __init__(self, base):
        self.base = Path(base).resolve()
        self.base.mkdir(parents=True, exist_ok=True)
        self.config = self.base / "Geräte.json"
        self.names_file = self.base / "Gerätenamen.json"
        saved = read_json(self.names_file) if self.names_file.exists() else {}
        self.names = {key: item["name"] for key, item in saved.items()}
        self.local_only = {key for key, item in saved.items() if not item["sync"]}
        for name in self.names.values():
            valid_name(name)
        self.devices = read_json(self.config) if self.config.exists() else {}
        if any(slot not in SLOTS for slot in self.devices.values()) or len(set(self.devices.values())) != len(self.devices):
            raise ValueError("Die Zuordnung der Geräte ist ungültig.")

    def folder(self, slot):
        if slot not in SLOTS:
            raise ValueError("Bitte Gerät 1 bis 6 wählen.")
        return self.base / f"Gerät-{slot:02d}"

    def register(self, identity, slot):
        self.folder(slot)
        if identity in self.devices and self.devices[identity] != slot:
            raise ValueError("Diese Karte ist bereits einem Gerät zugeordnet.")
        if slot in self.devices.values() and self.devices.get(identity) != slot:
            raise ValueError("Dieses Gerät ist bereits einer anderen Karte zugeordnet.")
        changed = {**self.devices, identity: slot}
        save_json(self.config, changed)
        self.devices = changed

    def unpair(self, slot):
        """Keep all snapshots when replacing a card."""
        self.folder(slot)
        devices = {key: value for key, value in self.devices.items() if value != slot}
        save_json(self.config, devices)
        self.devices = devices

    def name(self, identity):
        return self.names.get(identity, f"GERAET{self.devices[identity]}")

    def set_name(self, identity, name, sync=True):
        valid_name(name)
        if any(other != identity and self.name(other).casefold() == name.casefold() for other in self.devices):
            raise ValueError("Dieser Gerätename ist bereits vergeben.")
        updated = {**self.names, identity: name}
        local = self.local_only - {identity} if sync else self.local_only | {identity}
        save_json(self.names_file, {key: {"name": value, "sync": key not in local} for key, value in updated.items()})
        self.names = updated
        self.local_only = local

    def latest_path(self, slot):
        identity = next((key for key, value in self.devices.items() if value == slot), None)
        if identity:
            for log in sorted(self.folder(slot).glob("*/Status.json"), reverse=True):
                if read_json(log).get("identity") == identity:
                    return log.parent
        return None

    def latest(self, slot):
        path = self.latest_path(slot)
        return read_json(path / "Status.json") if path else {}

    def installation(self, root):
        versions = []
        for folder in titles(root).values():
            path = folder / "USUM.3gx"
            versions.append(current_version(path.read_bytes()) if present(path) else "–")
        if "Fremd" in versions:
            return "Fremdes Plugin"
        if versions.count("–") == 2:
            return "Shinyhelfer installieren"
        if "–" in versions:
            return "Edition ergänzen"
        return "Sichern + Update"

    def backup(self, root, identity, release=None, progress=None):
        root = Path(root).resolve()
        if self.base.is_relative_to(root) or not luma_ready(root):
            raise ValueError("Bitte eine Luma-SD-Karte wählen und das Programm auf dem PC ablegen.")
        if volume_id(root) != identity or identity not in self.devices:
            raise ValueError("SD-Karte gewechselt oder nicht zugeordnet. Bitte erneut prüfen.")
        slot = self.devices[identity]
        if progress:
            progress("Sicherung läuft")
        destination = self.folder(slot) / stamp()
        destination.mkdir(parents=True)
        status = {"time": datetime.now().isoformat(timespec="seconds"), "state": "Sicherung",
                  "identity": identity, "editions": {}}
        previous = {}
        errors = []
        for edition, folder in titles(root).items():
            entry = status["editions"][edition] = {}
            old = folder / "USUM.3gx"
            previous[old] = old.read_bytes() if present(old) else None
            if previous[old] is not None:
                save_bytes(destination / edition / "USUM.3gx", previous[old])
            entry["version"] = current_version(previous[old])
            if previous[old] is not None:
                entry["plugin_sha256"] = digest(previous[old])
            source = archive_path(folder)
            if source is not None:
                raw = source.read_bytes()
                save_bytes(destination / edition / "archiv.dat", raw)
                entry["sha256"] = digest(raw)
                try:
                    entry["count"] = len(arc.decode_dat(raw, f"{slot}:{edition}"))
                    if release:
                        require_archive_format(release.plugin, raw, writing=False)
                except ValueError as exc:
                    errors.append(f"{edition}: {exc}")
                    entry["error"] = str(exc)
        if volume_id(root) != identity:
            raise ValueError("Die SD-Karte wurde während der Sicherung gewechselt.")
        log = destination / "Status.json"
        status["state"] = "Archivfehler" if errors else "Gesichert"
        save_json(log, status)
        if errors:
            raise ValueError("Originale gesichert. Archivprüfung fehlgeschlagen.\n" + "\n".join(errors))
        if release is not None:
            if any(info["version"] == "Fremd" for info in status["editions"].values()):
                raise ValueError("Ein fremdes Plugin belegt USUM.3gx. Die Sicherung ist vorhanden.")
            missing = sum(value is None for value in previous.values())
            operation = ("Erstinstallation" if missing == 2 else "Edition ergänzt" if missing else "Aktualisiert")
            status.update(state="Installation", requested=release.version)
            save_json(log, status)
            changed = []
            try:
                if progress:
                    progress("Erstinstallation" if missing == 2 else "Edition ergänzen" if missing else "Update läuft")
                for path, old in previous.items():
                    if volume_id(root) != identity or (path.read_bytes() if present(path) else None) != old:
                        raise ValueError("Die Karte oder eine Plugin-Datei hat sich geändert.")
                    if old != release.plugin:
                        changed.append(path)
                        save_bytes(path, release.plugin)
                if progress:
                    progress("Prüfung von Ultra Sonne und Ultra Mond")
                if volume_id(root) != identity or any(path.read_bytes() != release.plugin for path in previous):
                    raise OSError("Die Prüfung beider Plugin-Dateien ist fehlgeschlagen.")
                for info in status["editions"].values():
                    info["version"] = release.version
                    info["plugin_sha256"] = digest(release.plugin)
                status.update(state=operation, installed=digest(release.plugin))
                save_json(log, status)
            except Exception as exc:
                status["state"] = "Fehler"
                try:
                    for path in reversed(changed):
                        if volume_id(root) != identity:
                            raise OSError("Andere SD-Karte eingelegt.")
                        if previous[path] is None:
                            path.unlink(missing_ok=True)
                        else:
                            save_bytes(path, previous[path])
                    save_json(log, status)
                except Exception as recovery:
                    raise OSError(f"Update unterbrochen. Sicherung: {destination}\n{recovery}") from exc
                raise
        return destination

    def sources(self, editions):
        for slot in SLOTS:
            for edition in editions:
                for log in sorted(self.folder(slot).glob("*/Status.json"), reverse=True):
                    status = read_json(log)
                    if self.devices.get(status.get("identity")) != slot:
                        continue
                    entry = status["editions"][edition]
                    if "sha256" not in entry:
                        continue
                    path = log.parent / edition / "archiv.dat"
                    raw = path.read_bytes()
                    if digest(raw) != entry["sha256"]:
                        raise ValueError(f"Die Sicherung wurde verändert: {path}")
                    yield slot, edition, raw
                    break


class Merge:
    def __init__(self, sources, transform=None):
        self.finds = {}
        self.origins = {}
        self.duplicates = 0
        self.conflicts = set()
        self.typed = False
        for slot, edition, raw in sources:
            self.typed |= raw.startswith((arc.TYPED_HEADER, arc.SNF6_HEADER))
            for find in arc.decode_dat(raw, f"{slot}:{edition}"):
                if not find.edition:
                    find = replace(find, edition=1 if edition == "US" else 2)
                if transform:
                    find = transform(find)
                    if find is None:
                        continue
                if find.id not in self.finds:
                    self.finds[find.id] = find
                    self.origins[find.id] = f"{slot:02d} / {edition}"
                elif self.finds[find.id] == find:
                    self.duplicates += 1
                else:
                    self.conflicts.add(find.id)
                    self.origins[find.id] += f", {slot:02d} / {edition}"

    def write(self, base, label):
        if self.conflicts or not self.finds:
            raise ValueError("Bitte zuerst die Archivvorschau prüfen.")
        if label not in ("US", "UM", "USUM"):
            raise ValueError("Ungültige Edition.")
        path = Path(base) / "Zusammengeführt" / label / stamp() / "Archiv" / "archiv.dat"
        finds = list(self.finds.values())
        data = arc.encode_dat(finds, typed=self.typed)
        if arc.decode_dat(data) != finds:
            raise ValueError("Die Prüfung des zusammengeführten Archivs ist fehlgeschlagen.")
        save_bytes(path, data)
        return path
