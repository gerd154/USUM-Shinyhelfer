"""Shinyhelfer SD manager. The program and its data folder can travel together."""
import os
from pathlib import Path
import sys
from time import monotonic
import tkinter as tk
from zipfile import BadZipFile
from tkinter import filedialog, messagebox, ttk

import archive as arc
import manager as core
import eject as windows
import library
import distribution
import batch
from editor import Editor

APP_NAME = "SH SD-Karten Manager"
VERSION = "0.9.0"
EJECT_DELAYS_MS = (1000, 2000, 3000)

BG, PANEL, WHITE, GOLD = "#111415", "#24292b", "#f2f1e9", "#ffda7c"
DIM, BORDER = "#b5bfbe", "#68716d"
FONT = "Consolas"
LABELS = {"US": "Ultra Sonne", "UM": "Ultra Mond", "USUM": "Beide Editionen"}


def label(parent, text="", color=WHITE, size=11):
    return tk.Label(parent, text=text, fg=color, bg=BG, font=(FONT, size), anchor="w")


def button(parent, text, action):
    return tk.Button(parent, text=text, command=action, fg=WHITE, bg=PANEL, font=(FONT, 10, "bold"),
                     relief="flat", cursor="hand2", activebackground=GOLD, activeforeground=BG,
                     padx=9, pady=5, disabledforeground="#838b89")


def row(parent, padding=(0, 10)):
    frame = tk.Frame(parent, bg=BG)
    frame.pack(fill="x", pady=padding)
    return frame


def batch_dialog(parent, title, message, offer_import, default_yes):
    dialog = tk.Toplevel(parent)
    dialog.withdraw()
    dialog.title(title)
    dialog.transient(parent)
    dialog.configure(bg=BG)
    dialog.resizable(False, False)
    result = None

    def choose(value):
        nonlocal result
        result = value
        dialog.destroy()

    frame = tk.Frame(dialog, bg=BG, padx=22, pady=18, highlightbackground=BORDER, highlightthickness=1)
    frame.pack(fill="both", expand=True)
    label(frame, title.upper(), GOLD, 13).pack(fill="x", pady=(0, 14))
    body = label(frame, message, WHITE, 10)
    body.configure(justify="left", wraplength=500)
    body.pack(fill="x", pady=(0, 18))
    choices = (("Ja", True), ("Nein", False), ("Abbrechen", None)) if offer_import else (
        ("Ja", True), ("Nein", False))
    controls = row(frame, (0, 0))
    buttons = []
    for caption, value in choices:
        item = button(controls, caption, lambda answer=value: choose(answer))
        item.configure(highlightthickness=1, highlightbackground=PANEL, highlightcolor=GOLD)
        item.pack(side="left", padx=2, fill="x", expand=True)
        item.bind("<Return>", lambda event, target=item: target.invoke())
        buttons.append(item)
    for i, item in enumerate(buttons):
        item.bind("<Left>", lambda event, index=i: buttons[index - 1].focus_set())
        item.bind("<Right>", lambda event, index=i: buttons[(index + 1) % len(buttons)].focus_set())
    dialog.bind("<Escape>", lambda event: choose(None))
    dialog.protocol("WM_DELETE_WINDOW", lambda: choose(None))
    dialog.update_idletasks()
    x = parent.winfo_rootx() + (parent.winfo_width() - dialog.winfo_reqwidth()) // 2
    y = parent.winfo_rooty() + (parent.winfo_height() - dialog.winfo_reqheight()) // 2
    dialog.geometry(f"+{max(0, x)}+{max(0, y)}")
    dialog.deiconify()
    dialog.grab_set()
    buttons[0 if default_yes else 1].focus_set()
    parent.wait_window(dialog)
    return result


def table(parent, columns, height):
    box = tk.Frame(parent, bg=BG, highlightbackground=BORDER, highlightthickness=1)
    box.pack(fill="both", expand=True)
    view = ttk.Treeview(box, columns=list(columns), show="headings", height=height, selectmode="browse")
    for title, width in columns.items():
        view.column(title, width=width, minwidth=40, anchor="center")
        view.heading(title, text=title)
    bar = ttk.Scrollbar(box, command=view.yview)
    view.configure(yscrollcommand=bar.set)
    bar.pack(side="right", fill="y")
    view.pack(fill="both", expand=True)
    view.tag_configure("odd", background="#1b2022")
    view.tag_configure("active", foreground=GOLD)
    return view


def fill(view, rows):
    view.delete(*view.get_children())
    for i, values in enumerate(rows):
        view.insert("", "end", values=values, tags=("odd",) if i % 2 else ())


class App:
    def __init__(self, root, base):
        self.root = root
        self.store = core.Store(base)
        self.release = None
        self.card = None
        self.available = {}
        self.auto = False
        self.run = None
        self.active_slot = None
        self.run_path = self.store.base / "Serienlauf.json"
        self.file_preview = {}
        self.installation = None
        self.busy = False
        self.eject_job = None
        self.stop_notice = ""
        self.stop_action = ""
        self.last_release = None
        self.completed = set()
        self.auto_eject = tk.BooleanVar(value=True)
        self.released = set()
        self.pending_probe = None
        self.wait_started = None
        self.page = 0
        self.preview = None
        self.manual_series = None
        self.preview_label = "USUM"
        root.title(f"{APP_NAME} {VERSION}")
        root.iconbitmap(default=str(Path(__file__).with_name("manager.ico")))
        root.configure(bg=BG)
        root.tk.call("tk", "scaling", min(1.7, float(root.tk.call("tk", "scaling"))))
        root.geometry("900x690")
        root.minsize(815, 590)
        root.option_add("*Font", "Consolas 10")
        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure("Treeview", fieldbackground=BG, background=BG, foreground=WHITE,
                        borderwidth=0, rowheight=29, font=(FONT, 10))
        style.configure("Treeview.Heading", background=PANEL, foreground=DIM,
                        relief="flat", font=(FONT, 10, "bold"))
        style.map("Treeview", background=[("selected", "#394440")], foreground=[("selected", GOLD)])
        style.configure("Vertical.TScrollbar", background=PANEL, troughcolor=BG, arrowcolor=DIM, borderwidth=0)
        style.configure("TFrame", background=BG)
        style.configure("TLabel", background=BG, foreground=WHITE, font=(FONT, 10))
        style.configure("Title.TLabel", foreground=GOLD, font=(FONT, 13))
        style.configure("Small.TLabel", foreground=DIM, font=(FONT, 9))
        style.configure("TEntry", fieldbackground=PANEL, foreground=WHITE, insertcolor=GOLD)
        style.configure("TCombobox", fieldbackground=PANEL, foreground=WHITE, arrowcolor=GOLD)
        style.map("TCombobox", fieldbackground=[("disabled", BG), ("readonly", PANEL)],
                  foreground=[("disabled", DIM), ("readonly", WHITE)])
        style.map("TEntry", fieldbackground=[("disabled", BG)], foreground=[("disabled", DIM)])
        root.option_add("*TCombobox*Listbox.background", PANEL)
        root.option_add("*TCombobox*Listbox.foreground", WHITE)
        root.option_add("*TCombobox*Listbox.selectBackground", GOLD)
        root.option_add("*TCombobox*Listbox.selectForeground", BG)
        box = tk.Frame(root, bg=BG, padx=15, pady=11, highlightthickness=1, highlightbackground=BORDER)
        box.pack(fill="both", expand=True, padx=7, pady=7)
        header = row(box, (0, 12))
        label(header, f"{APP_NAME.upper()}  /  {VERSION}", GOLD, 14).pack(side="left")
        self.status = label(header, "Bereit", DIM)
        self.status.pack(side="right")
        nav = row(box)
        self.tabs = []
        self.pages = []
        self.names = ("Geräte", "Sicherungen", "Zusammenführen", "Archiv-Editor")
        for i, name in enumerate(self.names):
            tab = button(nav, name.upper(), lambda index=i: self.show(index))
            tab.pack(side="left", expand=True, fill="x", padx=1)
            self.tabs.append(tab)
            self.pages.append(tk.Frame(box, bg=BG))
        self.footer = label(box, color=DIM, size=10)
        self.footer.pack(side="bottom", fill="x", pady=(8, 0))
        self.build_devices()
        self.build_backups()
        self.build_merge()
        self.editor = Editor(self.pages[3], self.store.base, self.editor_saved)
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.show(0)
        self.scan()
        root.after(1400, self.poll)

    def build_devices(self):
        page = self.pages[0]
        top = row(page)
        self.summary = label(top, size=12)
        self.summary.pack(side="left")
        self.zip_button = button(top, "ZIP wählen", self.select_zip)
        self.zip_button.pack(side="right")
        self.zip_text = label(page, "Keine Shinyhelfer-ZIP gewählt", DIM, 10)
        self.zip_text.pack(fill="x", pady=(0, 10))
        controls = row(page)
        self.sd_button = button(controls, "SD wählen", self.select_card)
        self.backup_button = button(controls, "Sichern", lambda: self.process(False))
        self.install_button = button(controls, "Sichern + Update", lambda: self.process(True))
        self.batch = button(controls, "Serienlauf starten", self.toggle_batch)
        self.cancel_run = button(controls, "Abbrechen", self.abort_batch)
        self.eject_button = button(controls, "SD sicher auswerfen", self.eject_selected)
        for item in (self.sd_button, self.backup_button, self.install_button, self.batch, self.eject_button):
            item.pack(side="left", fill="x", expand=True, padx=1)
        # A non-modal popup in the layout leaves every device row visible.
        self.popup = tk.Frame(page, bg=BG, highlightbackground=BORDER, highlightthickness=1,
                              padx=10, pady=5)
        self.popup.pack(fill="x", pady=(0, 9))
        self.step = label(self.popup, color=GOLD, size=11)
        self.step.pack(fill="x")
        self.action = label(self.popup, color=WHITE, size=10)
        self.action.configure(justify="left", wraplength=755)
        self.action.pack(fill="x", pady=(2, 0))
        self.popup.bind("<Configure>", lambda event: self.action.configure(wraplength=max(100, event.width - 26)))
        self.progress_grid = tk.Frame(self.popup, bg=BG)
        self.progress_cells = []
        for i in range(3):
            cells = []
            for j in range(7):
                cell = label(self.progress_grid, color=DIM, size=9)
                cell.grid(row=i, column=j, sticky="ew", padx=3)
                cells.append(cell)
                self.progress_grid.columnconfigure(j, weight=1)
            self.progress_cells.append(cells)
        self.devices = table(page, {"Nr.": 34, "Name": 114, "SD": 41, "US": 36, "UM": 36,
                                    "Plugin": 85, "Sicherung": 88, "Import": 68, "Dateien": 139, "Status": 98}, 6)
        for slot in core.SLOTS:
            self.devices.insert("", "end", iid=str(slot), tags=("odd",) if slot % 2 == 0 else ())
        self.devices.bind("<<TreeviewSelect>>", lambda event: self.enable_controls())
        self.devices.bind("<Double-1>", self.open_latest)
        detail = row(page, (10, 0))
        self.note = label(detail, color=DIM, size=10)
        self.note.pack(side="left")
        self.preview_button = button(detail, "Zielpfade", self.show_paths)
        self.preview_button.pack(side="right", padx=5)
        self.add_device = button(detail, "Gerät hinzufügen", self.configure_device)
        self.add_device.pack(side="right", padx=5)
        self.unpair = button(detail, "Gerät entfernen", self.unpair_device)
        self.unpair.pack(side="right")

    def build_backups(self):
        page = self.pages[1]
        top = row(page)
        label(top, "Sicherungen auf diesem PC", size=12).pack(side="left")
        button(top, "Datenordner", lambda: os.startfile(self.store.base)).pack(side="right")
        self.history = table(page, {"Gerät": 65, "Zeitpunkt": 188, "US": 65, "UM": 65,
                                    "Version": 128, "Status": 140}, 12)
        self.history.bind("<Double-1>", self.open_backup)
        self.history_paths = []

    def build_merge(self):
        page = self.pages[2]
        controls = row(page)
        self.scope = tk.StringVar(value="USUM")
        for key in ("US", "UM", "USUM"):
            tk.Radiobutton(controls, text=LABELS[key], variable=self.scope, value=key, bg=BG, fg=WHITE,
                           activebackground=BG, activeforeground=GOLD, selectcolor=PANEL,
                           command=self.refresh_merge).pack(side="left", padx=(0, 8))
        self.open_editor = button(controls, "Letztes Gesamtarchiv", lambda: self.show(3))
        self.open_editor.pack(side="right", padx=(6, 0))
        self.save_button = button(controls, "Archiv speichern", self.save_merge)
        self.save_button.pack(side="right")
        self.totals = label(page, color=GOLD)
        self.totals.pack(fill="x", pady=(0, 10))
        self.results = table(page, {"Quelle": 78, "Pokémon": 170, "Art": 115, "Stand": 98,
                                    "Bälle": 56, "Datum": 155, "Edition": 70}, 10)

    def show(self, page):
        if page == 3 and (self.auto or self.run_path.exists()):
            return
        self.page = page
        for i, tab in enumerate(self.tabs):
            self.pages[i].pack_forget()
            active = i == page
            tab.configure(fg=GOLD if active else WHITE, bg=BG if active else PANEL,
                          text=("› " if active else "") + self.names[i].upper())
        self.pages[page].pack(fill="both", expand=True)
        if page == 0:
            self.refresh_devices()
        elif page == 1:
            self.refresh_history()
        elif page == 2:
            self.refresh_merge()
        else:
            if not self.editor.dirty:
                self.editor.reload()
            self.footer.configure(text="Nur das letzte vollständige USUM-Gesamtarchiv · Doppelklick zum Bearbeiten")

    def editor_saved(self):
        self.footer.configure(text="Neue Fassung gespeichert. Die vorige bleibt als Sicherung erhalten.")

    def close(self):
        if self.eject_job is not None:
            self.root.after_cancel(self.eject_job)
            self.eject_job = None
            self.busy = False
            self.stop_batch("Serienlauf pausiert", "SD-Karte vor dem Entnehmen sicher auswerfen.")
        if self.editor.confirm_saved():
            self.root.destroy()

    def select_zip(self):
        path = filedialog.askopenfilename(parent=self.root, title="Gemeinsame Shinyhelfer-ZIP",
                                          filetypes=[("ZIP-Archiv", "*.zip")])
        if path:
            try:
                self.release = core.Release.load(path)
                self.stop_notice = self.stop_action = ""
                self.last_release = None
                self.zip_text.configure(text=f"Update {self.release.version}   ·   {self.release.path.name}")
                self.refresh_devices()
            except (OSError, ValueError, RuntimeError, BadZipFile) as exc:
                self.release = None
                self.zip_text.configure(text="Keine Shinyhelfer-ZIP gewählt")
                self.refresh_devices()
                self.error(exc)

    def select_card(self):
        path = filedialog.askdirectory(parent=self.root, title="Laufwerk der 3DS-SD-Karte wählen")
        if not path:
            return
        root = Path(path).resolve()
        try:
            if root != Path(root.anchor) or not core.luma_ready(root):
                self.show_hint("Luma3DS erforderlich", "Bitte das Hauptverzeichnis einer SD-Karte mit Luma3DS wählen.")
                return
            self.available[root] = core.volume_id(root)
            self.released.discard((root, self.available[root]))
            self.set_card(root)
            self.refresh_devices()
        except (OSError, ValueError) as exc:
            self.error(exc)

    def set_card(self, root):
        self.installation = self.store.installation(root) if root else None
        self.card = root
        self.devices.selection_remove(*self.devices.selection())
        if root and self.available[root] in self.store.devices:
            self.devices.selection_set(str(self.store.devices[self.available[root]]))

    def show_hint(self, step, action):
        self.step.configure(text=step)
        self.action.configure(text=action)
        if self.auto:
            active = self.active_slot
            rows = [("", [f"Gerät {n:02d}" for n in sorted(self.run.slots)])] + self.run.progress_rows(active)
            for i, cells in enumerate(self.progress_cells):
                values = [rows[i][0], *rows[i][1]] if i < len(rows) else []
                for j, cell in enumerate(cells):
                    value = values[j] if j < len(values) else ""
                    cell.configure(text=value, fg=GOLD if value in ("Aktiv", "Fertig") else DIM)
            self.progress_grid.pack(fill="x", pady=(3, 0))
        else:
            self.progress_grid.pack_forget()
        self.root.update_idletasks()

    def remaining(self):
        missing = sorted(self.run.slots - self.run.done)
        if len(missing) == 1:
            return f"Als Nächstes die SD-Karte von Gerät {missing[0]:02d} einlegen."
        return "Offen: " + ", ".join(f"{i:02d}" for i in missing) if missing else "Alle gewählten Geräte verarbeitet."

    def guide(self):
        slot = self.store.devices.get(self.available.get(self.card))
        if self.stop_notice:
            self.show_hint(self.stop_notice, self.stop_action)
        elif self.auto:
            progress = self.run.progress
            if self.last_release is not None:
                action = "SD-Karte freigegeben. Du kannst jetzt die nächste Karte einlegen."
                if self.run.complete:
                    action = "Letzte Karte freigegeben. Serienlauf wird abgeschlossen."
                self.show_hint(f"Gerät {self.last_release:02d} · {progress}", action + " " + self.remaining())
            elif len(self.available) > 1:
                self.show_hint("Mehrere Karten erkannt", "Für den Serienlauf nur eine Karte gleichzeitig einlegen.")
            elif self.run.pending is not None:
                self.show_hint(f"Gerät {self.run.pending:02d} · {progress} · Freigabe offen",
                               "Karte eingelegt lassen und „SD sicher auswerfen“ wählen.")
            elif self.card and slot not in self.run.slots:
                self.show_hint("Karte gehört nicht zu diesem Lauf", "SD sicher auswerfen. " + self.remaining())
            elif slot and slot in self.run.done:
                self.show_hint(f"Gerät {slot:02d} · {progress} · Bereits bearbeitet",
                               "SD sicher auswerfen. " + self.remaining())
            elif self.card:
                hint = "Karte eingelegt lassen. Der Manager prüft die Lesbarkeit."
                if self.file_preview and self.preview_card == self.card and self.run.pass_no == 1:
                    hint = "Zielpfade · " + " · ".join(f"{n} {state.lower()}" for state in ("Neu", "Ersetzen", "Identisch")
                                                       if (n := list(self.file_preview.values()).count(state)))
                if self.wait_started is not None and monotonic() - self.wait_started >= 30:
                    hint = "Karte und Kartenleser prüfen. Der Serienlauf prüft weiter."
                self.show_hint(f"Serienlauf aktiv · {progress}", hint + " " + self.remaining())
            else:
                self.show_hint(f"Serienlauf aktiv · {progress}", "Nächste SD-Karte einlegen. " + self.remaining())
        elif self.run_path.exists():
            self.show_hint("Serienlauf pausiert", "Serienlauf fortsetzen oder abbrechen. Die Sicherungen bleiben erhalten.")
        elif self.last_release is not None:
            self.show_hint("SD-Karte freigegeben", "Die Karte kann entnommen werden.")
        elif self.card:
            title = self.installation
            action = "ZIP wählen und Installation bestätigen. Plugin-Loader in Luma3DS aktivieren."
            if title == "Fremdes Plugin":
                action = "USUM.3gx ist bereits belegt. Die Installation ist gesperrt."
            elif title == "Sichern + Update":
                action = "Sichern, Shinyhelfer aktualisieren oder das Gesamtarchiv verwalten."
            if not slot:
                action = "Zuerst „Gerät hinzufügen“ wählen. " + action
            self.show_hint(title, action)
        else:
            self.show_hint("SD-Karte mit Luma3DS einlegen", "Für mehrere Karten „Serienlauf starten“ wählen.")

    def stop_batch(self, reason, action):
        self.auto = False
        self.wait_started = self.pending_probe = None
        self.stop_notice = reason
        self.stop_action = action
        self.refresh_devices()
        self.guide()

    def poll(self):
        try:
            if not self.busy:
                self.scan()
        except (OSError, ValueError) as exc:
            if self.auto and isinstance(exc, OSError):
                self.wait_for_card()
            elif self.auto:
                self.stop_batch("Serienlauf angehalten · SD-Erkennung fehlgeschlagen", str(exc))
            elif not self.stop_notice:
                self.footer.configure(text=f"SD prüfen. {exc}")
        finally:
            self.root.after(1400, self.poll)

    def wait_for_card(self, probe=None):
        self.pending_probe = probe
        if self.wait_started is None:
            self.wait_started = monotonic()
        self.guide()

    def scan(self):
        detected = {}
        for root in core.cards():
            try:
                detected[root] = core.volume_id(root)
            except (OSError, ValueError):
                continue
        was_released = bool(self.released)
        self.released.intersection_update(detected.items())
        if self.last_release is not None and not self.auto and was_released and not self.released:
            self.last_release = None
            self.guide()
        detected = {root: identity for root, identity in detected.items()
                    if (root, identity) not in self.released}
        if detected and not self.released:
            self.last_release = None
        if detected != self.available or (len(detected) == 1 and self.card is None):
            previous_identity = self.available.get(self.card)
            self.available = detected
            if len(detected) == 1:
                self.card = None
                self.set_card(next(iter(detected)))
            elif self.card not in detected or self.available.get(self.card) != previous_identity:
                self.set_card(None)
            self.refresh_devices()
        if self.auto and self.run.pending is not None:
            if self.card and self.store.devices.get(self.available[self.card]) == self.run.pending:
                if self.run.mode == 3 and self.run.pass_no == 1 and self.run.complete:
                    self.busy = True
                    self.active_slot = self.run.pending
                    try:
                        self.transfer_last_card(self.card, self.available[self.card], lambda text: self.show_hint(text, "Karte eingelegt lassen."))
                        if self.auto_eject.get():
                            self.auto_release(self.card, self.available[self.card])
                    finally:
                        self.active_slot = None
                        if self.eject_job is None:
                            self.busy = False
                            self.enable_controls()
            elif self.card:
                self.show_hint("Auswurf noch offen", f"Bitte zuerst Gerät {self.run.pending:02d} sicher freigeben.")
            return
        if self.auto and self.run.complete:
            if not self.released:
                try:
                    self.finish_batch()
                except (OSError, ValueError) as exc:
                    self.stop_batch("Serienlauf angehalten · Gesamtarchiv nicht erstellt", str(exc))
            return
        if self.auto and len(detected) == 1 and not self.busy:
            identity = next(iter(detected.values()))
            if self.store.devices.get(identity) in self.run.slots - self.run.done:
                probe = core.probe_card(self.card, identity)
                if probe != self.pending_probe:
                    if self.run.template and self.run.pass_no == 1:
                        self.file_preview = self.run.template.preview(self.card)
                        self.preview_card = self.card
                        self.enable_controls()
                    self.wait_for_card(probe)
                    return
                self.pending_probe = self.wait_started = None
                self.process(self.run.pass_no == 1 and self.run.series.release is not None)
                return
        self.pending_probe = None
        self.wait_started = None

    def enable_controls(self):
        known = self.card and self.available.get(self.card) in self.store.devices
        selected = self.card and (known or self.devices.selection())
        paused = self.run_path.exists() and not self.auto
        locked = self.auto or paused or self.busy
        self.tabs[3].configure(state="disabled" if locked else "normal")
        self.tabs[2].configure(state="disabled" if locked else "normal")
        self.open_editor.configure(state="disabled" if locked else "normal")
        self.preview_button.configure(state="normal" if self.file_preview else "disabled")
        slot = self.store.devices.get(self.available.get(self.card))
        handoff = self.auto and (slot == self.run.pending or (
            self.run.pending is None and slot not in self.run.slots - self.run.done))
        self.eject_button.configure(state="normal" if self.card and (not self.auto or handoff) and not self.busy else "disabled")
        self.backup_button.configure(state="normal" if selected and not locked else "disabled")
        self.install_button.configure(text=self.installation or "Sichern + Update",
            state="normal" if selected and self.installation != "Fremdes Plugin" and not locked else "disabled")
        self.zip_button.configure(state="disabled" if locked else "normal")
        self.sd_button.configure(state="disabled" if self.auto or self.busy else "normal")
        chosen = self.devices.selection()
        removable = chosen and int(chosen[0]) in self.store.devices.values() and not locked
        self.unpair.configure(state="normal" if removable else "disabled")
        self.add_device.configure(text="Gerätename" if known else "Gerät hinzufügen",
                                  state="normal" if self.card and not locked else "disabled")
        self.batch.configure(state="normal" if not self.busy else "disabled",
                             text="Pausieren" if self.auto else "Fortsetzen" if paused else "Serienlauf starten")
        if self.auto or paused:
            self.cancel_run.pack(side="left", fill="x", expand=True, padx=1)
        else:
            self.cancel_run.pack_forget()
        self.cancel_run.configure(state="disabled" if self.busy else "normal")

    def open_latest(self, event):
        item = self.devices.identify_row(event.y)
        if not item:
            return
        try:
            path = self.store.latest_path(int(item))
            if path:
                os.startfile(path)
            else:
                messagebox.showinfo("Sicherung", "Für diese Karte liegt noch keine Sicherung vor.", parent=self.root)
        except (OSError, ValueError) as exc:
            self.error(exc)

    def confirm_name(self, current, name):
        return batch_dialog(self.root, "Gerätenamen ersetzen?",
                            f"Ultra Sonne: {current['US'] or 'Leer'}\nUltra Mond: {current['UM'] or 'Leer'}\n\n"
                            f"Abweichende Namen durch {name} ersetzen?\nBei Nein werden nur leere Namen ergänzt.",
                            offer_import=False, default_yes=False)

    def configure_device(self):
        if not self.card or self.auto or self.run_path.exists():
            return False
        root = self.card
        identity = self.available[root]
        slot = self.store.devices.get(identity)
        try:
            if list(self.available.values()).count(identity) > 1:
                raise ValueError("Zwei Karten haben dieselbe Kennung. Bitte nur eine Karte einlegen.")
            current = core.card_names(root, identity)
            free = [i for i in core.SLOTS if i not in self.store.devices.values()]
            if not slot and not free:
                raise ValueError("Alle sechs Geräteplätze sind belegt.")
        except (ValueError, OSError) as exc:
            self.error(exc)
            return False
        dialog = tk.Toplevel(self.root)
        dialog.title("Geräteverwaltung")
        dialog.transient(self.root)
        dialog.configure(bg=BG, padx=20, pady=16)
        dialog.resizable(False, False)
        label(dialog, "GERÄT HINZUFÜGEN" if not slot else "GERÄTENAME", GOLD, 13).pack(fill="x", pady=(0, 10))
        line = row(dialog)
        label(line, "Geräteplatz").pack(side="left")
        choice = ttk.Combobox(line, width=5, state="readonly", values=[f"{i:02d}" for i in ([slot] if slot else free)])
        choice.pack(side="right")
        selected = self.devices.selection()
        preferred = int(selected[0]) if selected else None
        choice.set(f"{slot or (preferred if preferred in free else free[0]):02d}")
        for ed, value in current.items():
            label(dialog, f"{LABELS[ed]}: {value or 'Kein Name hinterlegt'}", DIM, 10).pack(fill="x")
        line = row(dialog, (12, 8))
        label(line, "Gerätename").pack(side="left")
        entry = ttk.Entry(line, width=25)
        entry.pack(side="right")
        known = {value for value in current.values() if value}
        def suggest(event=None):
            entry.delete(0, tk.END)
            entry.insert(0, self.store.names.get(identity) or (next(iter(known)) if len(known) == 1
                                                                  else f"GERAET{int(choice.get())}"))
        suggest()
        choice.bind("<<ComboboxSelected>>", suggest)
        sync = tk.BooleanVar(dialog, value=identity not in self.store.local_only)
        tk.Checkbutton(dialog, text="Namen in beiden Editionen eintragen, falls leer", variable=sync, bg=BG,
                       fg=WHITE, selectcolor=PANEL, activebackground=BG, activeforeground=GOLD).pack(anchor="w")
        notice = label(dialog, "", GOLD, 10)
        notice.configure(wraplength=420, justify="left")
        notice.pack(fill="x", pady=6)
        accepted = False

        def apply():
            nonlocal accepted
            name = entry.get()
            number = int(choice.get())
            try:
                core.check_card(root, identity)
                core.valid_name(name)
                if not slot:
                    self.store.register(identity, number)
                try:
                    self.store.set_name(identity, name, sync.get())
                    if sync.get():
                        snapshot = self.store.backup(root, identity)
                        core.sync_names(root, identity, name, snapshot, self.confirm_name)
                except (ValueError, OSError):
                    if not slot:
                        self.store.unpair(number)
                    raise
            except (ValueError, OSError) as exc:
                notice.configure(text=str(exc))
                return
            accepted = True
            dialog.destroy()

        controls = row(dialog, (4, 0))
        button(controls, "Abbrechen", dialog.destroy).pack(side="left")
        button(controls, "Speichern" if slot else "Gerät hinzufügen", apply).pack(side="right")
        dialog.bind("<Escape>", lambda event: dialog.destroy())
        dialog.grab_set()
        entry.focus_set()
        self.busy = True
        try:
            self.root.wait_window(dialog)
        finally:
            self.busy = False
        if accepted:
            self.set_card(root)
            self.refresh_devices()
        return accepted

    def unpair_device(self):
        slot = int(self.devices.selection()[0])
        if messagebox.askyesno("Zuordnung lösen", f"SD-Zuordnung für Gerät {slot:02d} lösen?\n"
                               "Alle Sicherungen bleiben erhalten.", parent=self.root):
            try:
                self.store.unpair(slot)
                self.set_card(self.card)
                self.refresh_devices()
            except OSError as exc:
                self.error(exc)

    def refresh_devices(self):
        release_hash = core.digest(self.release.plugin) if self.release else None
        self.completed.clear()
        identities = {slot: identity for identity, slot in self.store.devices.items()}
        for slot in core.SLOTS:
            info = self.store.latest(slot)
            editions = info.get("editions", {})
            versions = [editions.get(ed, {}).get("version", "–") for ed in core.EDITIONS]
            version = versions[0] if versions[0] == versions[1] else " / ".join(versions)
            date = info.get("time", "").replace("T", " ")
            drive = next((str(root) for root, identity in self.available.items()
                          if self.store.devices.get(identity) == slot), "–")
            state = info.get("state", "Zugeordnet" if slot in self.store.devices.values() else "Frei")
            if release_hash and all(editions.get(k, {}).get("plugin_sha256") == release_hash for k in core.EDITIONS):
                self.completed.add(slot)
                if state in ("Gesichert", "Aktualisiert"):
                    state = "Aktuell"
            rec = self.run.records.get(slot, {}) if self.run else {}
            if rec.get("installed"):
                version += " ✓"
            saved = "✓ US/UM" if rec.get("snapshot") else date[:10] or "–"
            imported = "✓ US/UM" if rec.get("imported") else "–"
            files = rec.get("files")
            detail = (f"{files['Neu']}N {files['Ersetzt']}E {files['Identisch']}I {files['Übersprungen']}Ü"
                      if files else "–")
            if self.run and slot in self.run.done and slot in identities:
                state = "Verarbeitet"
            elif self.auto and rec.get("done"):
                state = "Import offen"
            name = self.store.name(identities[slot]) if slot in identities else "–"
            values = (f"{slot:02d}", name, drive, *(editions.get(ed, {}).get("count", "–") for ed in core.EDITIONS),
                      version, saved, imported, detail, state)
            self.devices.item(str(slot), values=values, tags=("active",) if drive != "–" else ("odd",) if slot % 2 == 0 else ())
        summary = (self.run.progress if self.auto
                   else f"{len(self.completed)} / {len(self.store.devices)} aktualisiert")
        self.summary.configure(text=f"{len(self.store.devices)} / 6 Geräte   ·   {summary}")
        if self.card:
            slot = self.store.devices.get(self.available[self.card])
            text = f"Gerät {slot:02d}   ·   {self.card}" if slot else f"Neue SD   ·   {self.card}"
            hint = "Gerät hinzufügen" if not slot else self.store.name(self.available[self.card])
        else:
            text = "Mehrere Karten" if self.available else "Keine SD-Karte"
            hint = "SD wählen" if self.available else "Luma-SD einlegen"
        self.status.configure(text=text)
        if self.run and any(rec.get("files") for rec in self.run.records.values()):
            hint = "N neu · E ersetzt · I identisch · Ü übersprungen"
        self.note.configure(text=hint)
        if self.page == 0:
            self.footer.configure(text=self.stop_notice or ("Serienlauf aktiv. Karten einzeln einlegen."
                                  if self.auto else "Die Tabelle zeigt den letzten gesicherten Stand."))
        self.enable_controls()
        if not self.busy:
            self.guide()

    def batch_options(self, previous):
        dialog = tk.Toplevel(self.root)
        dialog.withdraw()
        dialog.title("Serienlauf starten")
        dialog.transient(self.root)
        dialog.resizable(False, False)
        dialog.configure(bg=BG)
        frame = tk.Frame(dialog, bg=BG, padx=22, pady=18, highlightbackground=BORDER, highlightthickness=1)
        frame.pack(fill="both", expand=True)
        label(frame, "SERIENLAUF STARTEN", GOLD, 13).pack(fill="x", pady=(0, 9))
        label(frame, "Luma3DS erforderlich · Neue Karten zuerst unter GERÄTE hinzufügen.", DIM, 10).pack(fill="x")
        label(frame, "Für Shinyhelfer den Plugin-Loader in Luma3DS aktivieren.", DIM, 10).pack(fill="x", pady=(0, 10))
        result = None
        release = self.release
        source = None
        install = tk.BooleanVar(dialog, value=bool(release))
        template = None
        saves = tk.BooleanVar(dialog, value=False)
        auto_eject = tk.BooleanVar(dialog, value=self.auto_eject.get())

        def checkbox(text, value):
            box = tk.Checkbutton(frame, text=text, variable=value, bg=BG, fg=WHITE, selectcolor=PANEL,
                                 activebackground=BG, activeforeground=GOLD, font=(FONT, 10), anchor="w")
            box.pack(fill="x", pady=(3, 0))
            return box

        def pick_zip():
            nonlocal release
            path = filedialog.askopenfilename(parent=dialog, title="Gemeinsame Shinyhelfer-ZIP",
                                              filetypes=[("ZIP-Archiv", "*.zip")])
            if not path:
                return
            try:
                release = core.Release.load(path)
            except (OSError, ValueError, RuntimeError, BadZipFile) as exc:
                messagebox.showerror(APP_NAME, str(exc), parent=dialog)
                return
            zip_name.configure(text=f"Shinyhelfer {release.version} · {release.path.name}")
            install.set(True)

        def pick_folder():
            nonlocal source, template
            path = filedialog.askdirectory(parent=dialog, title="Ordner zum Kopieren wählen, zum Beispiel 3ds")
            if path:
                try:
                    candidate = distribution.Template(path, self.store.base)
                    rows = candidate.preview(self.card)
                except (ValueError, OSError) as exc:
                    notice.configure(text=str(exc))
                    return
                template = candidate
                source = Path(path)
                folder_name.configure(text=str(source))
                saves.set(True)
                target.set(f"\\{template.target}")
                self.draw_paths(paths, rows, self.card)
                notice.configure(text="")

        def update_target(*args):
            if not source:
                return
            try:
                folder = distribution.destination(target.get())
                if template.target != folder:
                    template.retarget(folder)
                self.draw_paths(paths, dict.fromkeys(template.files, "Ziel"), None)
                notice.configure(text="")
            except (OSError, ValueError) as exc:
                fill(paths, [])
                notice.configure(text=str(exc))

        checkbox("Shinyhelfer installieren oder aktualisieren", install)
        line = row(frame, (2, 6))
        button(line, "ZIP wählen", pick_zip).pack(side="left", padx=(22, 8))
        zip_name = label(line, f"Shinyhelfer {release.version} · {release.path.name}" if release else "Keine ZIP gewählt", DIM, 10)
        zip_name.configure(wraplength=390)
        zip_name.pack(side="left")
        line = row(frame, (2, 4))
        label(line, "Archivabgleich", WHITE, 10).pack(side="left", padx=(0, 10))
        mode = ttk.Combobox(line, state="readonly", width=39, values=batch.MODES)
        mode.current(1)
        mode.pack(side="left")
        info = (f"{len(previous.finds)} Funde · {previous.path.parents[1].name[:10]}" if previous
                else "Noch kein vollständiges Gesamtarchiv vorhanden")
        label(frame, info, DIM, 10).pack(fill="x", padx=24, pady=(0, 3))
        if previous:
            label(frame, "Beim Import gelten die Änderungen und Löschungen aus dem Editor.", DIM, 10).pack(
                fill="x", padx=24, pady=(0, 8))
        checkbox("Spielstände verteilen", saves)
        line = row(frame, (2, 6))
        button(line, "Ordner wählen", pick_folder).pack(side="left", padx=(22, 8))
        folder_name = label(line, "Kein Vorlagenordner gewählt", DIM, 10)
        folder_name.configure(wraplength=390)
        folder_name.pack(side="left")
        label(frame, "Wähle den Ordner mit deinen Spielständen. Der Manager kopiert alle Dateien\n"
              "und Unterordner. Einzelne Spielstanddateien kannst du hier nicht auswählen.",
              DIM, 10).pack(fill="x", padx=22, pady=(0, 5))
        line = row(frame, (0, 5))
        label(line, "Zielordner auf der SD-Karte", WHITE, 10).pack(side="left", padx=(22, 8))
        target = tk.StringVar(dialog)
        ttk.Entry(line, textvariable=target).pack(side="left", fill="x", expand=True)
        target.trace_add("write", update_target)
        paths = self.path_table(frame)
        paths.configure(height=2)
        line = row(frame, (0, 8))
        label(line, "Bei vorhandenen Dateien", DIM, 10).pack(side="left", padx=(24, 8))
        policy = ttk.Combobox(line, state="readonly", width=29,
                              values=("Jedes Mal nachfragen", "Einmal für den gesamten Lauf"))
        policy.current(0)
        policy.pack(side="left")
        checkbox("SD-Karten nach der Prüfung automatisch auswerfen", auto_eject)
        selected = {i: tk.BooleanVar(dialog, value=True) for i in sorted(self.store.devices.values())}
        heading = row(frame, (8, 2))
        selection_label = label(heading, color=GOLD, size=10)
        selection_label.pack(side="left")
        choices = row(frame, (0, 0))
        for slot, flag in selected.items():
            tk.Checkbutton(choices, text=f"Gerät {slot:02d}", variable=flag, bg=BG, fg=WHITE,
                           selectcolor=PANEL, activebackground=BG, activeforeground=GOLD,
                           font=(FONT, 10), command=lambda: refresh_selection()).pack(side="left")
        def select_all(value):
            for flag in selected.values():
                flag.set(value)
            refresh_selection()

        button(heading, "Auswahl leeren", lambda: select_all(False)).pack(side="right")
        button(heading, "Alle auswählen", lambda: select_all(True)).pack(side="right", padx=5)
        notice = label(frame, "", GOLD, 10)
        notice.configure(wraplength=530, justify="left")
        notice.pack(fill="x", pady=(8, 6))

        def refresh_selection():
            number = sum(flag.get() for flag in selected.values())
            selection_label.configure(text=f"GERÄTE · {number} von {len(selected)} gewählt")
            launch.configure(text=f"{number} Gerät{'e' if number != 1 else ''} verarbeiten",
                             state="normal" if number else "disabled")

        def reuse():
            nonlocal source, template, release
            try:
                last = core.read_json(self.store.base / "Letzte Auswahl.json")
                missing = []
                for number, flag in selected.items():
                    flag.set(last["devices"].get(str(number)) in self.store.devices and
                             self.store.devices[last["devices"][str(number)]] == number)
                for number, identity in last["devices"].items():
                    if self.store.devices.get(identity) != int(number):
                        missing.append(f"Gerät {number} nicht mehr zugeordnet")
                refresh_selection()
                mode.current(last["mode"])
                policy.current(int(last["overwrite_all"]))
                auto_eject.set(last["auto_eject"])
                install.set(bool(last["zip"]))
                saves.set(bool(last["source"]))
                release = source = template = None
                target.set("")
                fill(paths, [])
                zip_name.configure(text="Keine ZIP gewählt")
                folder_name.configure(text="Kein Vorlagenordner gewählt")
                if install.get():
                    try:
                        release = core.Release.load(last["zip"])
                        zip_name.configure(text=f"Shinyhelfer {release.version} · {release.path.name}")
                        if release.version != last["version"]:
                            missing.append("ZIP-Version geändert. Bitte prüfen.")
                    except (OSError, ValueError, BadZipFile, RuntimeError):
                        zip_name.configure(text=f"ZIP fehlt oder ungültig: {last['zip']}")
                        missing.append("ZIP neu wählen")
                if saves.get():
                    try:
                        template = distribution.Template(last["source"], self.store.base, last.get("target"))
                        source = template.source
                        folder_name.configure(text=str(source))
                        target.set(f"\\{template.target}")
                    except (OSError, ValueError):
                        folder_name.configure(text=f"Ordner fehlt: {last['source']}")
                        missing.append("Ordner neu wählen")
                notice.configure(text=" · ".join(missing) or "Letzte Auswahl übernommen. Bitte vor dem Start prüfen.")
            except (OSError, ValueError, KeyError, TypeError) as exc:
                notice.configure(text=f"Letzte Auswahl nicht lesbar: {exc}")

        def start():
            nonlocal result
            if not any((install.get(), mode.current(), saves.get())):
                notice.configure(text="Bitte mindestens eine Aufgabe auswählen.")
                return
            if install.get() and not release:
                notice.configure(text="Bitte zuerst die gemeinsame Shinyhelfer-ZIP wählen.")
                return
            if saves.get() and not source:
                notice.configure(text="Bitte zuerst einen Spielstandordner auswählen.")
                return
            try:
                if install.get() and core.Release.load(release.path) != release:
                    raise ValueError("Die ZIP wurde geändert. Bitte neu auswählen.")
                if saves.get():
                    if distribution.destination(target.get()) != template.target:
                        raise ValueError("Bitte den Zielordner prüfen.")
                    self.draw_paths(paths, template.preview(self.card), self.card)
                run = batch.Run(self.store, mode.current(), release if install.get() else None, previous,
                                template if saves.get() else None, policy.current() == 1, auto_eject.get(),
                                slots={i for i, flag in selected.items() if flag.get()})
            except (OSError, ValueError, BadZipFile, RuntimeError) as exc:
                notice.configure(text=str(exc))
                return
            result = run
            dialog.destroy()

        controls = row(frame, (4, 0))
        launch = button(controls, "Serienlauf starten", start)
        launch.pack(side="right", padx=(8, 0))
        button(controls, "Abbrechen", dialog.destroy).pack(side="right")
        last_button = button(controls, "Letzte Auswahl", reuse)
        last_button.pack(side="left")
        if not (self.store.base / "Letzte Auswahl.json").is_file():
            last_button.configure(state="disabled")
        refresh_selection()
        if not selected:
            notice.configure(text="Bitte zuerst unter GERÄTE eine SD-Karte hinzufügen.")
        dialog.bind("<Escape>", lambda event: dialog.destroy())
        dialog.update_idletasks()
        x = self.root.winfo_rootx() + (self.root.winfo_width() - dialog.winfo_reqwidth()) // 2
        y = self.root.winfo_rooty() + (self.root.winfo_height() - dialog.winfo_reqheight()) // 2
        x = min(x, dialog.winfo_screenwidth() - dialog.winfo_reqwidth() - 12)
        y = min(y, dialog.winfo_screenheight() - dialog.winfo_reqheight() - 85)
        dialog.geometry(f"+{max(0, x)}+{max(0, y)}")
        dialog.deiconify()
        dialog.grab_set()
        self.root.wait_window(dialog)
        return result

    def path_table(self, parent):
        view = table(parent, {"Zielpfad": 335, "Aktion": 104}, 3)
        view.column("Zielpfad", anchor="w")
        view.bind("<Double-1>", lambda event: self.path_details(view, event))
        return view

    def path_details(self, view, event):
        item = view.identify_row(event.y)
        if item:
            messagebox.showinfo("Vollständiger Zielpfad", view.item(item, "values")[0],
                                parent=view.winfo_toplevel())

    def draw_paths(self, view, rows, card):
        root = str(card) if card else "\\"
        fill(view, [(root + str(relative), state) for relative, state in rows.items()])

    def show_paths(self):
        dialog = tk.Toplevel(self.root)
        dialog.title("Zielpfade · Doppelklick für vollständigen Pfad")
        dialog.transient(self.root)
        dialog.configure(bg=BG, padx=14, pady=14)
        view = self.path_table(dialog)
        self.draw_paths(view, self.file_preview, self.preview_card)
        button(dialog, "Schließen", dialog.destroy).pack(pady=(8, 0))

    def toggle_batch(self):
        if self.auto:
            self.stop_batch("Serienlauf pausiert · " + self.run.progress,
                            "Mit „Fortsetzen“ weitermachen. Karte vor dem Entnehmen sicher auswerfen.")
            return
        if not self.editor.confirm_saved():
            return
        try:
            if self.run_path.exists():
                run = batch.Run.restore(self.store)
            else:
                run = self.batch_options(library.latest(self.store.base))
                if not run:
                    return
                run.checkpoint()
        except (ValueError, OSError, KeyError, BadZipFile) as exc:
            self.error(exc)
            return
        self.run = run
        self.auto_eject.set(run.auto_eject)
        if run.series.release:
            self.release = run.series.release
            self.zip_text.configure(text=f"Shinyhelfer {self.release.version} · {self.release.path.name}")
        self.stop_notice = self.stop_action = ""
        self.last_release = None
        self.file_preview = {}
        self.pending_probe = self.wait_started = None
        self.auto = True
        self.show(0)

    def abort_batch(self):
        if not self.run_path.exists() or self.busy:
            return
        self.busy = True
        try:
            if not batch_dialog(self.root, "Serienlauf abbrechen",
                                "Den gespeicherten Fortschritt verwerfen?\nSicherungen und erledigte Aufgaben bleiben erhalten.",
                                offer_import=False, default_yes=False):
                return
        finally:
            self.busy = False
        self.run_path.unlink(missing_ok=True)
        self.stop_batch("Serienlauf abgebrochen", "Sicherungen bleiben erhalten. SD-Karte sicher auswerfen.")

    def confirm_overwrite(self, slot, target):
        if self.run.overwrite_all and self.run.choice is not None:
            return self.run.choice
        question = f"Gerät {slot:02d} · {target}\n\n"
        if self.run.overwrite_all:
            question += "Alle vorhandenen Zieldateien auf allen Karten dieses Laufs ersetzen?"
        else:
            question += "Diese Datei ersetzen?"
        question += "\n\nJa = ersetzen · Nein = überspringen · Abbrechen = Lauf beenden\nOriginale werden vor dem Ersetzen gesichert."
        answer = batch_dialog(self.root, "Spielstände verteilen", question, offer_import=True, default_yes=False)
        if self.run.overwrite_all:
            self.run.choice = answer
        return answer

    def finish_batch(self):
        summary = self.run.summary()
        if self.run.mode == 3 and self.run.pass_no == 1:
            self.stop_batch("Letzte Karte erforderlich", "Bitte die letzte Karte erneut einlegen und den Lauf fortsetzen.")
            return
        if self.run.mode == 1 and not self.run.revision:
            self.show_hint("Alle gewählten Geräte verarbeitet", "Gesamtarchiv wird erstellt und geprüft.")
            revision = self.run.series.finish()
            self.run.revision = revision
            self.run.checkpoint()
        if self.run.revision:
            summary = "Gesamtarchiv gespeichert. " + summary
        self.run.remember()
        self.run.forget()
        count = f" · {len(self.run.revision.finds)} Funde" if self.run.revision else ""
        total = len(self.run.slots)
        self.stop_batch(f"Serienlauf abgeschlossen · {total} von {total}{count}", summary)
        self.show_results()

    def show_results(self):
        dialog = tk.Toplevel(self.root)
        dialog.title("Serienlauf abgeschlossen")
        dialog.transient(self.root)
        dialog.configure(bg=BG, padx=16, pady=14)
        label(dialog, "SERIENLAUF ABGESCHLOSSEN", GOLD, 13).pack(fill="x", pady=(0, 10))
        for slot in sorted(self.run.slots):
            rec = self.run.records[slot]
            line = row(dialog, (0, 3))
            base = self.store.folder(slot)
            status = core.read_json(base / rec["snapshot"] / "Status.json")
            versions = " / ".join(status["editions"][ed]["version"] for ed in core.EDITIONS)
            archive = "US + UM übertragen" if rec.get("imported") else "Gesammelt" if self.run.mode in (1, 3) else "–"
            label(line, f"{slot:02d} · {self.store.name(rec['identity'])}", GOLD, 10).pack(side="left")
            for key, title in (("distribution", "Sicherung 2"), ("snapshot", "Sicherung 1")):
                if rec.get(key):
                    button(line, title, lambda path=base / rec[key]: os.startfile(path)).pack(side="right", padx=2)
            label(dialog, f"Plugin US / UM: {versions}   ·   Archiv: {archive}", WHITE, 10).pack(fill="x")
            if rec.get("names"):
                label(dialog, "Namen US / UM: " + " / ".join(rec["names"].values()), DIM, 9).pack(fill="x")
            if rec.get("skipped"):
                button(line, f"{len(rec['skipped'])} übersprungen",
                       lambda names=rec["skipped"]: self.show_skipped(dialog, names)).pack(side="right", padx=2)
        button(dialog, "Schließen", dialog.destroy).pack(pady=(10, 0))
        dialog.bind("<Escape>", lambda event: dialog.destroy())
        dialog.grab_set()

    def show_skipped(self, parent, names):
        dialog = tk.Toplevel(parent)
        dialog.title("Übersprungene Dateien")
        dialog.transient(parent)
        dialog.configure(bg=BG, padx=12, pady=12)
        view = table(dialog, {"Übersprungene Dateien": 540}, min(12, len(names)))
        view.column("Übersprungene Dateien", anchor="w")
        fill(view, [(name,) for name in names])
        view.bind("<Double-1>", lambda event: self.path_details(view, event))
        button(dialog, "Schließen", dialog.destroy).pack(pady=(8, 0))
        dialog.grab_set()
        parent.wait_window(dialog)
        parent.grab_set()

    def transfer_last_card(self, root, identity, progress):
        revision = self.run.prepare_distribution()
        decision = batch_dialog(self.root, "Durchlauf 2 von 2",
                                f"Gesamtarchiv mit {len(revision.finds)} Funden gespeichert.\n\n"
                                f"Abgeglichen: {', '.join(f'Gerät {i:02d}' for i in sorted(self.run.slots))}\n"
                                "Jetzt auf diese Karten in US und UM übertragen?\n"
                                "Die eingelegte Karte wird zuerst aktualisiert.",
                                offer_import=False, default_yes=False)
        if decision:
            self.run.start_distribution()
            self.run.collect(root, identity, progress, self.confirm_overwrite, None)
        else:
            self.run.mode = 1
            self.run.checkpoint()

    def eject_selected(self):
        if self.busy or not self.card:
            return
        if self.auto:
            slot = self.store.devices.get(self.available[self.card])
            if slot != self.run.pending and (self.run.pending is not None or slot in self.run.slots - self.run.done):
                return
        self.busy = True
        self.enable_controls()
        try:
            self.release_card(self.card, self.available[self.card])
        except (OSError, ValueError) as exc:
            self.show_hint("Auswurf fehlgeschlagen · Karte eingelegt lassen",
                           f"{exc} Erneut „SD sicher auswerfen“ wählen.")
            self.footer.configure(text="Auswurf fehlgeschlagen. Karte eingelegt lassen und erneut versuchen.")
        finally:
            self.busy = False
            self.enable_controls()

    def release_card(self, root, identity):
        slot = self.store.devices.get(identity)
        prefix = f"Gerät {slot:02d}" if slot else str(root)
        self.show_hint(f"{prefix} · Auswurf läuft", "Karte bis zur Freigabe eingelegt lassen.")
        core.check_card(root, identity)
        windows.eject(root, identity)
        self.released.add((root, identity))
        if self.run and self.run.pending is not None and self.run.pending == slot and self.run_path.exists():
            if self.run.mode != 3 or self.run.pass_no != 1 or not self.run.complete:
                self.run.pending = None
            self.run.checkpoint()
        self.last_release = slot
        self.wait_started = self.pending_probe = None
        self.stop_notice = self.stop_action = ""
        self.available.pop(root, None)
        self.set_card(None)
        self.refresh_devices()
        self.status.configure(text="SD freigegeben")
        self.guide()
        self.footer.configure(text=f"{root} von Windows freigegeben. Karte kann entnommen werden.")

    def auto_release(self, root, identity, retry=0):
        self.eject_job = None
        slot = self.store.devices[identity]
        try:
            self.release_card(root, identity)
        except (OSError, ValueError) as exc:
            if isinstance(exc, windows.VolumeBusy) and retry < len(EJECT_DELAYS_MS):
                delay = EJECT_DELAYS_MS[retry]
                self.show_hint(f"Gerät {slot:02d} · Auswurf erneut versuchen ({retry + 1}/{len(EJECT_DELAYS_MS)})",
                               "Windows konnte die Karte noch nicht sperren. Bitte eingelegt lassen. "
                               f"Nächster Versuch in {delay // 1000} s. " + self.remaining())
                self.eject_job = self.root.after(delay, self.auto_release, root, identity, retry + 1)
                return
            self.show_hint(f"Serienlauf wartet · Gerät {slot:02d} · Auswurf fehlgeschlagen",
                           f"{exc} Karte eingelegt lassen und „SD sicher auswerfen“ wählen.")
            self.footer.configure(text="Nach der manuellen Freigabe läuft die Serie automatisch weiter.")
        finally:
            if self.eject_job is None:
                self.busy = False
                self.enable_controls()

    def process(self, update):
        if self.busy or not self.card:
            return
        if update and not self.auto and not self.release:
            self.select_zip()
            if not self.release:
                return
        identity = self.available[self.card]
        slot = self.store.devices.get(identity)
        self.busy = True
        self.stop_notice = ""
        self.enable_controls()
        try:
            core.check_card(self.card, identity)
            if list(self.available.values()).count(identity) > 1:
                raise ValueError("Zwei Karten haben dieselbe Kennung. Bitte nur eine Karte einlegen.")
            if self.installation == "Fremdes Plugin" and update:
                raise ValueError("Ein fremdes Plugin belegt USUM.3gx. Installation abgebrochen.")
            if not slot:
                if self.auto:
                    return
                self.busy = False
                if not self.configure_device():
                    return
                self.busy = True
                slot = self.store.devices[identity]
            if update and not self.auto and not messagebox.askyesno(
                    self.installation, f"Gerät {slot:02d} · {self.installation} ({self.release.version})?\n"
                    "US und UM werden vorher gesichert.", parent=self.root):
                self.refresh_devices()
                return
            def progress(step):
                self.show_hint(f"Gerät {slot:02d} · {step}", "Karte eingelegt lassen.")

            if self.auto:
                self.active_slot = slot
                self.run.collect(self.card, identity, progress, self.confirm_overwrite, self.file_preview, self.confirm_name)
                if self.run.mode == 3 and self.run.pass_no == 1 and self.run.complete:
                    self.transfer_last_card(self.card, identity, progress)
            else:
                self.store.backup(self.card, identity, self.release if update else None, progress=progress)
            if update:
                self.installation = "Sichern + Update"
            self.refresh_devices()
            if self.auto and self.auto_eject.get():
                self.auto_release(self.card, identity)
                return
            result = f"Shinyhelfer {self.release.version} · Geprüft" if update else "Verarbeitet" if self.auto else "Gesichert"
            self.show_hint(f"Gerät {slot:02d} · {result}",
                           "SD sicher auswerfen. Erst nach Freigabe entnehmen. " + (self.remaining() if self.auto else ""))
            self.footer.configure(text=f"Gerät {slot:02d} · {result} · SD jetzt sicher auswerfen.")
        except distribution.Cancelled:
            self.run.forget()
            self.stop_batch("Serienlauf abgebrochen", "Spielstände dieser Karte wurden nicht verändert. SD sicher auswerfen.")
        except (OSError, ValueError) as exc:
            if self.auto:
                device = f"Gerät {slot:02d}" if slot else "SD-Karte"
                self.stop_batch(f"Serienlauf angehalten · {device} · Verarbeitung fehlgeschlagen",
                                f"{exc} Karte prüfen und Serienlauf fortsetzen oder abbrechen.")
            else:
                self.refresh_devices()
                self.error(exc)
        finally:
            self.active_slot = None
            if self.eject_job is None:
                self.busy = False
                self.enable_controls()

    def refresh_history(self):
        self.history_paths = sorted(self.store.base.glob("Gerät-??/*/Status.json"),
                                    key=lambda p: p.parent.name, reverse=True)
        values = []
        for path in self.history_paths:
            info = core.read_json(path)
            ed = info["editions"]
            versions = [ed[k].get("version", "–") for k in core.EDITIONS]
            version = versions[0] if versions[0] == versions[1] else " / ".join(versions)
            values.append((path.parents[1].name[-2:], info["time"].replace("T", " "),
                           ed["US"].get("count", "–"), ed["UM"].get("count", "–"), version, info["state"]))
        fill(self.history, values)
        self.footer.configure(text="Doppelklick öffnet die Sicherung mit den getrennten Ordnern US und UM.")

    def open_backup(self, event):
        item = self.history.identify_row(event.y)
        if item:
            os.startfile(self.history_paths[self.history.index(item)].parent)

    def refresh_merge(self):
        self.preview_label = self.scope.get()
        editions = list(core.EDITIONS) if self.preview_label == "USUM" else [self.preview_label]
        self.preview = self.manual_series = None
        self.save_button.configure(state="disabled")
        fill(self.results, [])
        try:
            snapshots = {}
            if self.preview_label == "USUM":
                for slot in self.store.devices.values():
                    path = self.store.latest_path(slot)
                    if path:
                        snapshots[slot] = path
            if snapshots and len(snapshots) == len(self.store.devices):
                previous = library.latest(self.store.base)
                self.manual_series = library.Series(self.store, None, previous, False)
                self.manual_series.snapshots = snapshots
                sources = list(library.sources(snapshots))
                self.preview = library.combine(snapshots, previous, allow_conflicts=True, store=self.store)
            else:
                sources = list(self.store.sources(editions))
                self.preview = core.Merge(sources)
        except (OSError, ValueError) as exc:
            self.totals.configure(text="Archivprüfung fehlgeschlagen")
            self.error(exc)
            return
        merged = self.preview
        scope = " · Gesamtarchiv" if self.manual_series else " · Teilauswahl"
        self.totals.configure(text=f"{len(merged.finds)} Funde   ·   {merged.duplicates} Duplikate   ·   {len(merged.conflicts)} Konflikte" + scope)
        rows = []
        for uid, find in merged.finds.items():
            kind = "Konflikt" if uid in merged.conflicts else "Zufallsfund" if find.random else arc.method(find.key)
            field = "multi" if find.has_multi else "encounters"
            stand = "–" if find.random else "Unbekannt" if field in find.unknown else getattr(find, field)
            balls = "Unbekannt" if "balls" in find.unknown else find.balls
            rows.append((merged.origins[uid], arc.display(arc.name(find.key)), kind, stand, balls,
                         " ".join(find.date_parts).strip() or "–", "US" if find.edition == 1 else "UM"))
        fill(self.results, rows)
        for item, uid in zip(self.results.get_children(), merged.finds):
            if uid in merged.conflicts:
                self.results.item(item, tags=("active",))
        if merged.finds and not merged.conflicts and not self.auto:
            self.save_button.configure(state="normal")
        self.footer.configure(text="Gleiche Fund-ID mit abweichenden Daten. Bitte Sicherungen prüfen." if merged.conflicts else
                              f"{len(sources)} Archive · " + ("Letzter Stand aller eingerichteten Geräte · Im Editor nutzbar"
                              if self.manual_series else "Teilauswahl · Nur als separate Datei speichern"))

    def save_merge(self):
        if self.auto or self.run_path.exists() or not self.editor.confirm_saved():
            return
        try:
            if self.manual_series:
                path = self.manual_series.finish().path
            else:
                path = self.preview.write(self.store.base, self.preview_label)
            self.footer.configure(text=f"{len(self.preview.finds)} Funde gespeichert.")
            messagebox.showinfo("Archiv gespeichert", str(path), parent=self.root)
        except (OSError, ValueError) as exc:
            self.error(exc)

    def error(self, exc):
        messagebox.showerror(APP_NAME, str(exc), parent=self.root)


def main():
    home = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
    root = tk.Tk()
    try:
        App(root, home / "Shinyhelfer-Daten")
        root.mainloop()
    except (OSError, ValueError) as exc:
        messagebox.showerror(APP_NAME, str(exc), parent=root)
        root.destroy()


if __name__ == "__main__":
    main()
