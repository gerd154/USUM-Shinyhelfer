"""Transfer a fixed template to an assigned Luma SD card, preserving originals."""
from pathlib import Path, PureWindowsPath
import os
import re
import stat

import manager as core


class Cancelled(Exception):
    pass


def check_path(path):
    if path.is_symlink() or path.is_junction():
        raise ValueError(f"Verknüpfungen werden nicht unterstützt: {path}")
    if path.exists() and path.stat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f"Umgeleiteter Pfad: {path}")


def destination(text):
    value = str(text).replace("/", "\\")
    if value.startswith("\\\\") or not value.strip("\\"):
        raise ValueError("Bitte einen Ordner auf der SD-Karte angeben.")
    parts = value.strip("\\").split("\\")
    for part in parts:
        if (not part or part.startswith(" ") or part.endswith((" ", "."))
                or re.search(r'[<>:"|?*\x00-\x1f]', part) or PureWindowsPath(part).is_reserved()
                or len(part.encode("utf-16-le")) > 510):
            raise ValueError(f"Ungültiger Zielordner: {text}")
    if parts[0].casefold() in ("luma", "nintendo 3ds", "boot.firm", "boot.3dsx"):
        raise ValueError(f"Geschützter Zielordner: {parts[0]}")
    return Path(*parts)


class Template:
    def __init__(self, source, base, target=None):
        self.source = Path(source).resolve(strict=True)
        if self.source == Path(self.source.anchor) or base.is_relative_to(self.source) or self.source.is_relative_to(base):
            raise ValueError("Bitte einen eigenen Vorlagenordner auf dem PC wählen.")
        if not self.source.is_dir():
            raise ValueError("Bitte einen Vorlagenordner auswählen.")
        self.files = {}
        self.target = destination(self.source.name if target is None else target)
        self.directories = {self.target, *self.target.parents} - {Path(".")}
        for folder, dirs, names in os.walk(self.source, onerror=self.fail):
            for name in dirs + names:
                check_path(Path(folder) / name)
            for name in dirs:
                self.directories.add(self.target / (Path(folder) / name).relative_to(self.source))
            for name in names:
                path = Path(folder) / name
                relative = self.target / path.relative_to(self.source)
                if not core.present(path):
                    raise ValueError(f"Datei fehlt: {path}")
                self.files[relative] = core.digest(path.read_bytes())
        if not self.files:
            raise ValueError("Der Vorlagenordner enthält keine Dateien.")

    @staticmethod
    def fail(error):
        raise error

    def retarget(self, folder):
        target = destination(folder)
        paths = {target / path.relative_to(self.target): digest for path, digest in self.files.items()}
        directories = {target / path.relative_to(self.target) for path in self.directories
                       if path.is_relative_to(self.target)}
        self.directories = directories | (set(target.parents) - {Path(".")})
        self.target, self.files = target, paths

    def preview(self, root=None):
        rows = {}
        for relative, expected in self.files.items():
            source = self.source / relative.relative_to(self.target)
            check_path(source)
            if core.digest(source.read_bytes()) != expected:
                raise ValueError(f"Die Vorlage wurde verändert: {relative}")
            if root is None:
                rows[relative] = "Ziel"
                continue
            target = root / relative
            for part in (target, *target.parents):
                if part == root:
                    break
                check_path(part)
            if not core.present(target):
                rows[relative] = "Neu"
            elif core.digest(target.read_bytes()) == expected:
                rows[relative] = "Identisch"
            else:
                rows[relative] = "Ersetzen"
        return rows

    def transfer(self, store, root, identity, confirm, progress, preview=None, skipped=None):
        core.check_card(root, identity)
        if self.source.is_relative_to(root) or store.base.is_relative_to(root):
            raise ValueError("Vorlage und Sicherungsordner müssen auf dem PC liegen.")
        slot = store.devices[identity]
        backup = store.folder(slot) / "Spielstände" / core.stamp()
        selected = {}
        counts = dict.fromkeys(("Neu", "Ersetzt", "Identisch", "Übersprungen"), 0)
        progress("Spielstände prüfen")
        rows = self.preview(root)
        if preview is not None and rows != preview:
            raise ValueError("Die Zieldateien haben sich seit der Vorschau geändert.")
        for relative, state in rows.items():
            source, target = self.source / relative.relative_to(self.target), root / relative
            data = source.read_bytes()
            if core.digest(data) != self.files[relative]:
                raise ValueError(f"Die Vorlage wurde während des Serienlaufs verändert: {relative}")
            old = target.read_bytes() if core.present(target) else None
            if old == data:
                counts["Identisch"] += 1
                continue
            if old is not None:
                choice = confirm(slot, target)
                if choice is None:
                    raise Cancelled()
                if not choice:
                    if skipped is not None:
                        skipped.append(str(relative))
                    counts["Übersprungen"] += 1
                    continue
            selected[relative] = (old, data)
            counts["Ersetzt" if old is not None else "Neu"] += 1
        core.check_card(root, identity)
        for relative, (old, data) in selected.items():
            if old is not None:
                core.save_bytes(backup / relative, old)
        for relative in sorted(self.directories, key=lambda p: len(p.parts)):
            check_path(root / relative)
            (root / relative).mkdir(exist_ok=True)
        changed = []
        try:
            for relative, (old, data) in selected.items():
                core.check_card(root, identity)
                target = root / relative
                if (target.read_bytes() if core.present(target) else None) != old:
                    raise ValueError(f"Die Zieldatei wurde inzwischen geändert: {target}")
                progress(f"Spielstände übertragen · {len(changed) + 1}/{len(selected)}")
                changed.append(relative)
                core.save_bytes(target, data)
            core.check_card(root, identity)
            if any((root / path).read_bytes() != selected[path][1] for path in changed):
                raise OSError("Spielstandprüfung fehlgeschlagen.")
        except Exception as exc:
            try:
                for relative in reversed(changed):
                    core.check_card(root, identity)
                    target = root / relative
                    old, data = selected[relative]
                    if not core.present(target) or target.read_bytes() != data:
                        continue
                    if old is None:
                        target.unlink()
                    else:
                        core.save_bytes(target, old)
            except Exception as recovery:
                raise OSError(f"Übertragung unterbrochen. Sicherungen unter {backup}. {recovery}") from exc
            raise
        return counts
