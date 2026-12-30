"""Versioned USUM archives, editor decisions and per-run card snapshots."""
from dataclasses import dataclass, fields, replace
from pathlib import Path

import archive as arc
import manager as core

FIELD_NAMES = {f.name for f in fields(arc.Find)} - {"id"}


@dataclass
class Revision:
    path: Path
    finds: dict
    typed: bool
    changes: dict
    deleted: set
    added: set

    def apply(self, find):
        if find.id in self.deleted:
            return None
        if find.id not in self.changes:
            return find
        edited = self.finds[find.id]
        changes = self.changes[find.id]
        values = {key: getattr(edited, key) for key in changes}
        affected = changes & set(arc.OPTIONAL)
        if "time" in changes:
            affected.update(("date", "clock"))
        values["unknown"] = (find.unknown - affected) | (edited.unknown & affected)
        return replace(find, **values).validate()

    def edit(self, base, finds):
        edited = {f.id: f for f in finds}
        if len(edited) != len(finds):
            raise ValueError("Doppelte Fund-ID.")
        changes = {key: set(value) for key, value in self.changes.items()}
        for uid in edited.keys() & self.finds.keys():
            delta = {key for key in FIELD_NAMES if getattr(edited[uid], key) != getattr(self.finds[uid], key)}
            changed_flags = edited[uid].unknown ^ self.finds[uid].unknown
            delta.update(changed_flags - {"date", "clock"})
            if changed_flags & {"date", "clock"}:
                delta.add("time")
            if delta:
                changes.setdefault(uid, set()).update(delta)
        removed = self.finds.keys() - edited.keys()
        for uid in removed:
            changes.pop(uid, None)
        added = (self.added | (edited.keys() - self.finds.keys())) - removed
        current = latest(base)
        if current is None or self.path != current.path:
            raise ValueError("Das Gesamtarchiv wurde zwischenzeitlich geändert. Bitte neu laden.")
        return save_revision(base, edited, self.typed, changes, self.deleted | removed, added)


def directory(base):
    return Path(base) / "Zusammengeführt" / "USUM"


def latest(base):
    for folder in sorted(directory(base).glob("*"), reverse=True):
        if not folder.is_dir():
            continue
        path = folder / "Archiv" / "archiv.dat"
        marker = folder / "Revision.json"
        if not marker.is_file():
            # Only completed revisions are usable. Pre-0.4 manual merges
            # have no record of which cards were used and remain separate.
            continue
        meta = core.read_json(marker)
        data = path.read_bytes()
        if core.digest(data) != meta["sha256"]:
            raise ValueError(f"Das Gesamtarchiv wurde verändert: {path}")
        finds = {f.id: f for f in arc.decode_dat(data)}
        changes = {uid: set(keys) for uid, keys in meta["changes"].items()}
        deleted = set(meta["deleted"])
        added = set(meta["added"])
        if (not changes.keys() <= finds.keys() or not added <= finds.keys() or deleted & finds.keys()
                or any(not keys <= FIELD_NAMES for keys in changes.values())):
            raise ValueError("Die Bearbeitungsvermerke passen nicht zum Gesamtarchiv.")
        return Revision(path, finds, data.startswith((arc.TYPED_HEADER, arc.SNF6_HEADER)), changes, deleted, added)
    return None


def save_revision(base, finds, typed, changes, deleted, added):
    data = arc.encode_dat(list(finds.values()), typed=typed)
    if arc.decode_dat(data) != list(finds.values()):
        raise ValueError("Das Gesamtarchiv konnte nicht verifiziert werden.")
    folder = directory(base) / core.stamp()
    folder.mkdir(parents=True, exist_ok=False)
    path = folder / "Archiv" / "archiv.dat"
    core.save_bytes(path, data)
    core.save_bytes(path.with_suffix(".txt"), arc.encode_txt(finds.values()).encode("utf-8"))
    exchange = arc.plugin_txt(finds.values())
    if arc.decode_txt(exchange) != finds:
        raise ValueError("Die TXT-Fassung für Shinyhelfer konnte nicht verifiziert werden.")
    core.save_bytes(path.with_name("Shinyhelfer.txt"), exchange.encode("utf-8"))
    # Publish only after the DAT has been written and verified.
    core.save_json(folder / "Revision.json", {
        "sha256": core.digest(data), "changes": {uid: sorted(keys) for uid, keys in changes.items()},
        "deleted": sorted(deleted), "added": sorted(added)
    })
    return Revision(path, finds, data.startswith((arc.TYPED_HEADER, arc.SNF6_HEADER)), changes, deleted, added)


def sources(snapshots):
    for slot, folder in sorted(snapshots.items()):
        status = core.read_json(folder / "Status.json")
        for edition, entry in status["editions"].items():
            if "sha256" not in entry:
                continue
            data = (folder / edition / "archiv.dat").read_bytes()
            if core.digest(data) != entry["sha256"]:
                raise ValueError(f"Gerät {slot:02d} / {edition}: Sicherung wurde verändert.")
            yield slot, edition, data


def original_devices(store, snapshots, finds, previous):
    """Use only checked pre-import evidence. A copied find has no new origin."""
    pending = {uid for uid, find in finds.items() if not find.device}
    if previous:
        pending -= previous.added
        pending -= {uid for uid, edits in previous.changes.items() if "device" in edits}
    if not pending or set(snapshots) != set(store.devices.values()):
        return {}
    first = {}
    locations = {}
    names = {}
    for folder in sorted(directory(store.base).glob("*/Revision.json")):
        path = folder.parent / "Archiv" / "archiv.dat"
        meta = core.read_json(folder)
        raw = path.read_bytes()
        if core.digest(raw) != meta["sha256"]:
            raise ValueError(f"Archivhistorie verändert: {path}")
        for original in arc.decode_dat(raw):
            if original.id in pending:
                first.setdefault(original.id, folder.parent.name)
    identities = {slot: identity for identity, slot in store.devices.items()}
    for slot in core.SLOTS:
        if slot not in identities:
            continue
        for log in sorted(store.folder(slot).glob("*/Status.json")):
            if log.parent.name > snapshots[slot].name:
                continue
            status = core.read_json(log)
            if status.get("identity", identities[slot]) != identities[slot]:
                continue
            for _, edition, raw in sources({slot: log.parent}):
                for find in arc.decode_dat(raw, f"{slot}:{edition}"):
                    if find.id not in pending or log.parent.name > first.get(find.id, snapshots[slot].name):
                        continue
                    if find.edition and find.edition != (1 if edition == "US" else 2):
                        continue
                    if find.edition and finds[find.id].edition != find.edition:
                        continue
                    locations.setdefault(find.id, set()).add(slot)
                    if find.device:
                        names.setdefault(find.id, set()).add(find.device)
    # A removed or replaced card can be the original source of a copied find.
    # Do not infer a new owner from a partial history.
    if any(store.devices.get(core.read_json(log).get("identity")) != slot
           for slot in core.SLOTS for log in store.folder(slot).glob("*/Status.json")):
        return {}
    result = {}
    for uid, slots in locations.items():
        if len(slots) == 1 and len(names.get(uid, ())) <= 1:
            slot = next(iter(slots))
            result[uid] = next(iter(names.get(uid, ())), store.name(identities[slot]))
    return result


def combine(snapshots, previous=None, importing=False, allow_conflicts=False, store=None):
    """A complete revision is cumulative. Only an explicit deletion removes a find."""
    result = core.Merge(sources(snapshots), transform=previous.apply if previous else None)
    if previous:
        # Compare after applying editor overrides, so stale cards cannot undo an edit.
        for uid, original in previous.finds.items():
            if uid not in result.finds:
                result.origins[uid] = "Gesamtarchiv"
            elif result.finds[uid] != original:
                result.conflicts.add(uid)
        result.finds = {**previous.finds, **result.finds}
        result.typed |= previous.typed
    result.assigned = {}
    if store and not result.conflicts:
        result.assigned = original_devices(store, snapshots, result.finds, previous)
        for uid, name in result.assigned.items():
            result.finds[uid] = replace(result.finds[uid], device=name).validate()
    if result.conflicts and not allow_conflicts:
        uid = min(result.conflicts)
        raise ValueError(f"Abweichende Funddaten für {uid} ({result.origins[uid]}). "
                         "Die betroffenen Archive bleiben unverändert.")
    return result


class Series:
    def __init__(self, store, release, revision, importing):
        self.store = store
        self.release = release
        self.previous = revision
        self.importing = bool(revision and importing)
        if self.importing and release:
            core.require_archive_format(release.plugin, revision.path.read_bytes(), writing=True)
        self.snapshots = {}
        self.slots = set(store.devices.values())

    def add(self, root, identity, progress):
        slot = self.store.devices[identity]
        if slot in self.snapshots:
            raise ValueError("Dieses Gerät wurde bereits verarbeitet.")
        snapshot = self.store.backup(root, identity, self.release, progress=progress)
        if self.importing:
            progress("Gesamtarchiv in US und UM übernehmen")
            merged = combine({slot: snapshot}, self.previous, importing=True)
            data = arc.encode_dat(list(merged.finds.values()), typed=merged.typed)
            self.write_archives(root, identity, snapshot, data, progress)
        self.snapshots[slot] = snapshot

    def distribute(self, root, identity, revision, progress):
        slot = self.store.devices[identity]
        if slot not in self.snapshots:
            raise ValueError("Diese Karte gehört nicht zum ersten Durchlauf.")
        current = latest(self.store.base)
        if not current or current.path != revision.path or current.finds != revision.finds:
            raise ValueError("Das Gesamtarchiv hat sich seit der Zusammenführung geändert.")
        progress("Archive mit Durchlauf 1 vergleichen")
        original = self.snapshots[slot]
        status = core.read_json(original / "Status.json")
        core.check_card(root, identity)
        for edition, title in core.titles(root).items():
            path = core.archive_path(title)
            expected = status["editions"][edition].get("sha256")
            if (core.digest(path.read_bytes()) if path else None) != expected:
                raise ValueError(f"{edition}: Das Archiv wurde seit Durchlauf 1 geändert. Bitte neu sammeln.")
        snapshot = self.store.backup(root, identity, progress=progress)
        data = revision.path.read_bytes()
        self.write_archives(root, identity, snapshot, data, progress)
        return snapshot

    def write_archives(self, root, identity, snapshot, data, progress):
        core.check_card(root, identity)
        arc.decode_dat(data)
        for edition, title in core.titles(root).items():
            path = title / "USUM.3gx"
            if not core.present(path):
                raise ValueError("Shinyhelfer muss für US und UM installiert sein.")
            plugin = path.read_bytes()
            try:
                core.require_archive_format(plugin, data, writing=True)
            except ValueError as exc:
                raise ValueError(f"{edition}: {exc}") from exc
        status = core.read_json(snapshot / "Status.json")
        targets = {}
        for edition, title in core.titles(root).items():
            info = status["editions"][edition]
            path = core.archive_path(title) or title / "Shinyhelfer" / "Archiv" / "archiv.dat"
            old = (snapshot / edition / "archiv.dat").read_bytes() if "sha256" in info else None
            if old is not None and core.digest(old) != info["sha256"]:
                raise ValueError("Die Sicherung stimmt nicht mit dem Original überein.")
            targets[path] = old

        def check_card():
            if core.volume_id(root) != identity:
                raise ValueError("SD-Karte gewechselt. Bitte das ursprüngliche Gerät prüfen.")

        changed = []
        try:
            for path, old in targets.items():
                check_card()
                if (path.read_bytes() if core.present(path) else None) != old:
                    raise ValueError("Eine Archivdatei auf der Karte wurde geändert.")
                if old != data:
                    changed.append(path)
                    core.save_bytes(path, data)
            progress("Beide Archive auf der SD-Karte prüfen")
            check_card()
            if any(path.read_bytes() != data for path in targets):
                raise OSError("Die Prüfung der beiden Archive ist fehlgeschlagen.")
        except Exception as exc:
            try:
                for path in reversed(changed):
                    check_card()
                    if targets[path] is None:
                        path.unlink(missing_ok=True)
                    else:
                        core.save_bytes(path, targets[path])
            except Exception as recovery:
                raise OSError(f"Import unterbrochen. Originale unter {snapshot}. {recovery}") from exc
            raise

    def finish(self):
        if not self.slots or set(self.snapshots) != self.slots:
            raise ValueError("Für das Gesamtarchiv fehlen noch Geräte.")
        previous = self.previous
        current = latest(self.store.base)
        if (current.path if current else None) != (previous.path if previous else None):
            raise ValueError("Das Gesamtarchiv wurde während des Serienlaufs geändert.")
        merged = combine(self.snapshots, previous, self.importing, store=self.store)
        changes = {uid: set(keys) for uid, keys in previous.changes.items()} if previous else {}
        for uid in merged.assigned:
            changes.setdefault(uid, set()).add("device")
        return save_revision(self.store.base, merged.finds, merged.typed,
                             changes, previous.deleted if previous else set(),
                             previous.added if previous else set())
