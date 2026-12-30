"""Persistent state for a selected-card run. Only verified operations are checkpointed."""
from pathlib import Path

import distribution
import library
import manager as core

MODES = ("Kein Archivabgleich", "Nur sammeln", "Letztes Gesamtarchiv verteilen",
         "Sammeln und anschließend verteilen")


class Run:
    def __init__(self, store, mode, release, previous, template, overwrite_all, auto_eject, slots=None):
        if mode not in range(len(MODES)) or (mode == 2 and not previous):
            raise ValueError("Für den Import fehlt ein vollständiges Gesamtarchiv.")
        self.store = store
        self.mode = mode
        self.requested_mode = mode
        self.series = library.Series(store, release, previous, mode == 2)
        self.slots = set(store.devices.values() if slots is None else slots)
        if not self.slots or not self.slots <= set(store.devices.values()):
            raise ValueError("Bitte mindestens ein eingerichtetes Gerät auswählen.")
        self.series.slots = self.slots
        self.identities = {slot: key for key, slot in store.devices.items() if slot in self.slots}
        self.zip_path = str(release.path.resolve()) if release else None
        self.zip_version = release.version if release else None
        self.source = str(template.source) if template else None
        self.target = str(template.target) if template else None
        self.template = template
        self.overwrite_all = overwrite_all
        self.auto_eject = auto_eject
        self.choice = None
        self.pass_no = 1
        self.revision = None
        self.records = {}
        self.pending = None
        self.path = store.base / "Serienlauf.json"

    @property
    def done(self):
        return {slot for slot, rec in self.records.items()
                if rec.get("imported" if self.pass_no == 2 else "done")}

    @property
    def complete(self):
        return self.done == self.slots

    @property
    def progress(self):
        prefix = f"Durchlauf {self.pass_no} von 2 · " if self.mode == 3 else ""
        return f"{prefix}{len(self.done)} von {len(self.slots)} verarbeitet"

    def checkpoint(self):
        release = self.series.release
        meta = {
            "mode": self.mode, "requested_mode": self.requested_mode, "pass": self.pass_no,
            "devices": self.identities, "zip_path": self.zip_path, "zip_version": self.zip_version,
            "original_source": self.source,
            "target": self.target,
            "release": [str(release.path.resolve()), core.digest(release.plugin)] if release else None,
            "source": str(self.template.source) if self.template else None,
            "files": {str(k): v for k, v in self.template.files.items()} if self.template else {},
            "previous": self.series.previous.path.parents[1].name if self.series.previous else None,
            "revision": self.revision.path.parents[1].name if self.revision else None,
            "archive_hash": core.digest((self.revision or self.series.previous).path.read_bytes())
                            if self.revision or self.series.previous else None,
            "overwrite_all": self.overwrite_all, "choice": self.choice, "auto_eject": self.auto_eject,
            "records": self.records, "pending": self.pending
        }
        core.save_json(self.path, meta)

    @classmethod
    def restore(cls, store):
        meta = core.read_json(store.base / "Serienlauf.json")
        current = library.latest(store.base)
        if (current.path.parents[1].name if current else None) != (meta["revision"] or meta["previous"]):
            raise ValueError("Das Gesamtarchiv hat sich geändert. Bitte den Lauf prüfen.")
        if current and core.digest(current.path.read_bytes()) != meta["archive_hash"]:
            raise ValueError("Das gespeicherte Gesamtarchiv wurde verändert.")
        release = None
        if meta["release"] and meta["pass"] == 1:
            release = core.Release.load(meta["release"][0])
            if core.digest(release.plugin) != meta["release"][1]:
                raise ValueError("Die ZIP wurde seit der Pause verändert.")
        template = None
        if meta["source"] and meta["pass"] == 1:
            template = distribution.Template(meta["source"], store.base, meta.get("target"))
            if {str(k): v for k, v in template.files.items()} != meta["files"]:
                raise ValueError("Der Vorlagenordner wurde seit der Pause verändert.")
        identities = {int(k): v for k, v in meta.get("devices", {}).items()}
        run = cls(store, meta["mode"], release, current, template, meta["overwrite_all"], meta["auto_eject"],
                  identities or None)
        if identities and identities != run.identities:
            raise ValueError("Die Gerätezuordnung wurde seit der Pause geändert.")
        run.zip_path = meta.get("zip_path", run.zip_path)
        run.zip_version = meta.get("zip_version", run.zip_version)
        run.source = meta.get("original_source", run.source)
        run.target = meta.get("target", run.target)
        run.requested_mode = meta.get("requested_mode", run.mode)
        run.pass_no = meta["pass"]
        run.choice = meta["choice"]
        run.pending = meta["pending"]
        run.revision = current if meta["revision"] else None
        run.records = {int(k): v for k, v in meta["records"].items()}
        for slot, rec in run.records.items():
            if run.identities.get(slot) != rec["identity"]:
                raise ValueError(f"Gerät {slot:02d} wurde neu zugeordnet.")
            if rec.get("snapshot"):
                path = store.folder(slot) / rec["snapshot"]
                if path.parent != store.folder(slot) or not (path / "Status.json").is_file():
                    raise ValueError("Eine Sicherung fehlt. Bitte den Lauf prüfen.")
                run.series.snapshots[slot] = path
        list(library.sources(run.series.snapshots))
        return run

    def remember(self):
        core.save_json(self.store.base / "Letzte Auswahl.json", {
            "devices": self.identities, "mode": self.requested_mode, "zip": self.zip_path, "version": self.zip_version,
            "source": self.source, "target": self.target,
            "overwrite_all": self.overwrite_all, "auto_eject": self.auto_eject
        })

    def forget(self):
        self.path.unlink(missing_ok=True)

    def collect(self, root, identity, progress, confirm, preview, confirm_name=None):
        slot = self.store.devices[identity]
        if self.identities.get(slot) != identity:
            raise ValueError("Diese Karte gehört nicht zum gewählten Serienlauf.")
        if slot in self.done:
            raise ValueError("Diese Karte wurde bereits verarbeitet.")
        rec = self.records.setdefault(slot, {"identity": identity})
        if rec["identity"] != identity:
            raise ValueError("Diese Gerätezuordnung wurde geändert.")
        if self.pass_no == 2:
            snapshot = self.series.distribute(root, identity, self.revision, progress)
            rec.update(imported=True, distribution=snapshot.name)
        else:
            if not rec.get("snapshot"):
                self.series.add(root, identity, progress)
                rec.update(snapshot=self.series.snapshots[slot].name, installed=bool(self.series.release),
                           imported=self.series.importing)
                self.checkpoint()
            if not rec.get("names_checked"):
                progress("Gerätenamen in Ultra Sonne und Ultra Mond prüfen")
                current = core.card_names(root, identity)
                if identity not in self.store.names:
                    known = {value for value in current.values() if value}
                    self.store.set_name(identity, next(iter(known)) if len(known) == 1 else self.store.name(identity))
                rec["names"] = current
                if identity not in self.store.local_only:
                    rec["names"] = core.sync_names(root, identity, self.store.name(identity),
                                                   self.series.snapshots[slot], confirm_name)
                rec["names_checked"] = True
                self.checkpoint()
            if self.template and not rec.get("files"):
                skipped = []
                rec["files"] = self.template.transfer(self.store, root, identity, confirm, progress, preview, skipped)
                rec["skipped"] = skipped
            rec["done"] = True
        self.pending = slot
        self.checkpoint()

    def prepare_distribution(self):
        if not self.complete or self.mode != 3 or self.pass_no != 1:
            raise ValueError("Die Sammlung ist noch nicht abgeschlossen.")
        if not self.revision:
            self.revision = self.series.finish()
            self.checkpoint()
        return self.revision

    def start_distribution(self):
        if not self.revision:
            raise ValueError("Kein geprüftes Gesamtarchiv.")
        self.pass_no = 2
        self.pending = None
        self.checkpoint()

    def progress_rows(self, active=None):
        rows = []
        for title, field in ([("Sammeln", "done"), ("Verteilen", "imported")] if self.mode == 3
                             else [("Aufgaben", "done")]):
            row = []
            for slot in sorted(self.slots):
                done = self.records.get(slot, {}).get(field)
                running = active == slot and (self.mode != 3 or (field == "imported") == (self.pass_no == 2))
                row.append("Fertig" if done else "Aktiv" if running else "Offen")
            rows.append((title, row))
        return rows

    def summary(self):
        files = [rec["files"] for rec in self.records.values() if rec.get("files")]
        if not files:
            return "Alle gewählten Aufgaben sind erledigt."
        counts = {k: sum(row[k] for row in files) for k in files[0]}
        return (f"{sum(counts.values())} Dateien geprüft · {counts['Neu']} neu · {counts['Ersetzt']} ersetzt · "
                f"{counts['Identisch']} identisch · {counts['Übersprungen']} übersprungen")
