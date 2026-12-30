"""The editor works on the newest complete USUM revision only."""
import tkinter as tk
from tkinter import ttk, messagebox, filedialog, font
from dataclasses import replace
from datetime import datetime
from pathlib import Path
from uuid import uuid4

import archive as arc
import archive_pdf
import library
import manager as core

BG, PANEL, WHITE, GOLD = "#111415", "#24292b", "#f2f1e9", "#ffda7c"
DIM, FONT = "#b5bfbe", "Consolas"
TARGETS = arc.choices()


def button(parent, text, action, primary=False):
    return tk.Button(parent, text=text, command=action, bg=PANEL, fg=GOLD if primary else WHITE,
                     activebackground=GOLD, activeforeground=BG, relief="flat", padx=10, pady=5,
                     font=(FONT, 10, "bold"), disabledforeground="#838b89")


def normalize(text):
    text = text.casefold().replace("ä", "ae").replace("ö", "oe").replace("ü", "ue")
    return "".join(c for c in text if not c.isspace() and c != "-")


class Picker(ttk.Entry):
    """Keep the last confirmed choice separate from the current search text."""
    def __init__(self, parent, selected, width=54, above=False):
        self.text = tk.StringVar()
        super().__init__(parent, textvariable=self.text, width=width)
        self.above = above
        self.selected = selected
        self.confirmed = ""
        self.targets = {}
        self.matches = []
        self.panel = ttk.Frame(parent.winfo_toplevel())
        self.bind("<Destroy>", lambda event: self.panel.destroy())
        self.list = tk.Listbox(self.panel, font=(FONT, 10), bg=PANEL, fg=WHITE, exportselection=False,
                               selectbackground=GOLD, selectforeground=BG,
                               activestyle="none", takefocus=False)
        scroll = ttk.Scrollbar(self.panel, command=self.list.yview)
        scroll.pack(side="right", fill="y")
        self.list.configure(yscrollcommand=scroll.set)
        self.list.pack(fill="both", expand=True)
        self.text.trace_add("write", self.filter)
        self.bind("<Down>", lambda event: self.move(1))
        self.bind("<Up>", lambda event: self.move(-1))
        self.bind("<Return>", self.choose)
        self.bind("<Escape>", self.cancel)
        self.bind("<FocusOut>", self.cancel)
        self.bind("<FocusIn>", lambda event: self.selection_range(0, "end"))
        self.bind("<ButtonRelease-1>", self.open)
        self.list.bind("<ButtonPress-1>", self.click)
        self.list.bind("<Motion>", self.hover)
        self.list.bind("<ButtonRelease-1>", lambda event: "break")
        scroll.bind("<ButtonPress-1>", lambda event: self.focus_set())

    def open(self, event):
        if not self.instate(["disabled"]) and not self.panel.winfo_manager():
            self.selection_range(0, "end")
            self.filter(all_items=True)

    def reset(self, targets, label):
        self.targets = targets
        self.confirmed = label
        self.cancel()
        self.selected()

    def filter(self, *args, all_items=False):
        query = "" if all_items else normalize(self.text.get())
        self.matches = [label for label in self.targets if query in normalize(label)]
        self.list.delete(0, "end")
        self.list.insert("end", *(self.matches or ["Keine Treffer"]))
        self.list.configure(height=min(7, max(1, len(self.matches))))
        self.panel.place(in_=self, x=0, rely=0 if self.above else 1, relwidth=1,
                         anchor="sw" if self.above else "nw")
        self.panel.lift()
        if self.matches:
            self.highlight(0)

    def highlight(self, index):
        self.list.selection_clear(0, "end")
        self.list.selection_set(index)
        self.list.see(index)

    def move(self, step):
        if not self.panel.winfo_manager():
            self.filter(all_items=True)
        elif self.matches:
            self.highlight((self.list.curselection()[0] + step) % len(self.matches))
        return "break"

    def hover(self, event):
        if self.matches:
            self.highlight(self.list.nearest(event.y))

    def click(self, event):
        self.hover(event)
        return self.choose()

    def choose(self, event=None):
        if self.panel.winfo_manager() and self.matches:
            self.confirmed = self.matches[self.list.curselection()[0]]
            self.cancel()
            self.selected()
            self.selection_range(0, "end")
        return "break"

    def cancel(self, event=None):
        if event and not self.panel.winfo_manager():
            return
        if self.text.get() != self.confirmed:
            self.text.set(self.confirmed)
        self.panel.place_forget()
        self.icursor("end")
        return "break"


class FindDialog(tk.Toplevel):
    def __init__(self, parent, find, edition, focus=None):
        super().__init__(parent)
        self.transient(parent)
        self.configure(bg=BG)
        self.title("Fund bearbeiten" if find else "Neuer Fund")
        self.resizable(False, False)
        self.original = find
        self.result = None
        self.values = {}
        self.fields = {}
        self.labels = {}
        self.key = None
        body = ttk.Frame(self, padding=20)
        body.pack(fill="both", expand=True)
        body.columnconfigure(1, weight=1)
        ttk.Label(body, text=self.title(), style="Title.TLabel").grid(row=0, columnspan=2, sticky="w", pady=(0, 14))

        def field(row, label, value, options=None, changed=None, above=False):
            variable = tk.StringVar(value=value)
            self.values[label] = variable
            self.labels[label] = ttk.Label(body, text=label)
            self.labels[label].grid(row=row, column=0, sticky="w", padx=(0, 16), pady=4)
            if changed is not None:
                def commit():
                    if variable.get() != widget.confirmed:
                        variable.set(widget.confirmed)
                        changed(True)
                widget = Picker(body, commit, above=above)
                widget.reset(options, value)
            elif options is None:
                widget = ttk.Entry(body, textvariable=variable, width=38)
            else:
                widget = ttk.Combobox(body, textvariable=variable, values=options, width=35, state="readonly")
            widget.grid(row=row, column=1, sticky="ew", pady=4)
            self.fields[label] = widget
            return widget

        self.random = tk.BooleanVar(value=bool(find and find.random))
        self.random_control = tk.Checkbutton(body, text="Zufallsfund", variable=self.random,
            command=self.update_kind, bg=BG, fg=WHITE, selectcolor=PANEL,
            activebackground=BG, activeforeground=GOLD)
        self.random_control.grid(row=0, column=1, sticky="e", pady=(0, 14))
        self.method = field(1, "Methode", arc.method(find.key) if find else arc.METHODS[0],
                              arc.METHODS, self.change_method)
        ttk.Label(body, text="Pokémon / Form").grid(row=2, column=0, sticky="w")
        self.target = self.fields["Pokémon / Form"] = Picker(body, self.change_target)
        self.target.grid(row=2, column=1, sticky="ew", pady=4)
        self.target_gender = field(3, "Gesuchtes Geschlecht", arc.GENDERS[find.key >> 18] if find else arc.GENDERS[0], arc.GENDERS[:3])
        self.fund_gender = field(4, "Geschlecht des Funds", arc.GENDERS[find.gender] if find else arc.GENDERS[0], arc.GENDERS)
        def number(name, default):
            return "Unbekannt" if find and name in find.unknown else default

        field(5, "Begegnungen", number("encounters", find.encounters if find else 0))
        field(6, "Multi-Begegnungen", number("multi", find.multi if find and find.has_multi else ""))
        field(7, "Geworfene Bälle", number("balls", find.balls if find else 0))
        self.phase = field(8, "Phase", number("phase", find.phase if find and find.phase else ""))
        date, time = find.date_parts if find else ("", "")
        field(9, "Datum", date)
        field(10, "Uhrzeit", time)
        field(11, "Edition", arc.EDITIONS[find.edition if find else edition],
                arc.EDITIONS, self.update_locations, above=True)
        field(12, "Gerätename", find.device if find else "")
        self.place_field = field(13, "Fundort", "", (), lambda event: None, above=True)
        self.update_locations()
        ttk.Label(body, text="Datum und Uhrzeit einzeln oder leer · TT.MM.JJJJ / HH:MM\nUnbekannte Zähler: „Unbekannt“ eingeben. Multi und Phase leer = entfällt.",
                  style="Small.TLabel").grid(row=14, columnspan=2, sticky="w", pady=(10, 4))
        actions = ttk.Frame(body)
        actions.grid(row=15, columnspan=2, sticky="e", pady=(12, 0))
        button(actions, "Abbrechen", self.destroy).pack(side="left", padx=8)
        button(actions, "Übernehmen", self.accept, True).pack(side="left")
        self.bind("<Escape>", lambda event: self.destroy())
        self.change_method(None)
        self.update_kind()
        self.update_idletasks()
        self.geometry(f"+{max(0, parent.winfo_rootx() + (parent.winfo_width()-self.winfo_width())//2)}"
                      f"+{max(0, parent.winfo_rooty() + (parent.winfo_height()-self.winfo_height())//2)}")
        self.grab_set()
        widget = self.fields.get(focus, self.target)
        if widget.instate(["disabled"]):
            widget = self.target
        widget.focus_set()
        widget.selection_range(0, "end")

    def update_locations(self, event=None):
        edition = arc.EDITIONS.index(self.values["Edition"].get())
        self.locations = {"": 0}
        for zone, name in arc.ZONES.get(edition, {}).items():
            self.locations.setdefault(arc.display(name), zone)
        if self.original and self.original.edition == edition and self.original.zone:
            self.locations[arc.display(self.original.location)] = self.original.zone
        self.place_field.configure(state="normal" if edition else "disabled")
        label = arc.display(self.original.location) if event is None and self.original else ""
        self.place_field.reset(sorted(self.locations), label)
        self.values["Fundort"].set(label)

    def change_method(self, event):
        targets = dict(TARGETS[self.method.confirmed])
        label = next(iter(targets))
        if event is None and self.original:
            key = self.original.key & 0x3ffff
            label = arc.target_label(key)
            targets[label] = key
        self.target.reset(targets, label)

    def change_target(self, event=None):
        key = self.target.targets[self.target.confirmed]
        if key == self.key:
            return
        selectable, codes = arc.gender_options(key)
        if self.key is not None:
            self.target_gender.set(arc.GENDERS[0])
            self.fund_gender.set(arc.GENDERS[codes[0]])
        self.key = key
        self.fund_gender.configure(values=[arc.GENDERS[i] for i in codes])
        for label, enabled in (("Gesuchtes Geschlecht", selectable), ("Geschlecht des Funds", codes != (3,))):
            self.fields[label].configure(state="readonly" if enabled else "disabled")
            self.labels[label].state(["!disabled" if enabled else "disabled"])
        if codes == (3,):
            self.fund_gender.set(arc.GENDERS[3])
        self.update_kind()

    def update_kind(self):
        random_allowed = self.method.confirmed not in ("Starter", "Geschenke")
        self.random_control.configure(state="normal" if random_allowed else "disabled")
        if not random_allowed:
            self.random.set(False)
        random = self.random.get()
        for label in ("Begegnungen", "Multi-Begegnungen"):
            self.fields[label].configure(state="disabled" if random else "normal")
            if random:
                self.values[label].set("0" if label == "Begegnungen" else "")
        if random:
            self.target_gender.set(arc.GENDERS[0])
            self.target_gender.configure(state="disabled")
        elif self.key:
            self.target_gender.configure(state="readonly" if arc.gender_options(self.key)[0] else "disabled")
        allowed = self.method.confirmed in ("Wild", "SOS") and not random
        self.phase.configure(state="normal" if allowed else "disabled")
        if not allowed:
            self.values["Phase"].set("")

    def accept(self):
        try:
            def value(label):
                return self.values[label].get().strip()

            unknown = set()

            def number(label, name, optional=False):
                text = value(label)
                if text.casefold() == "unbekannt":
                    unknown.add(name)
                    return 0
                if optional and not text:
                    return 0
                if not text.isascii() or not text.isdecimal():
                    raise ValueError(f"{label} benötigt eine ganze Zahl ab 0.")
                return int(text)

            key = self.key | (arc.GENDERS.index(self.target_gender.get()) << 18)
            gender = arc.GENDERS.index(value("Geschlecht des Funds"))
            if self.original and self.key == (self.original.key & 0x3ffff) and self.fund_gender.instate(["disabled"]):
                gender = self.original.gender
            date, clock = ("" if value(label).casefold() == "unbekannt" else value(label)
                           for label in ("Datum", "Uhrzeit"))
            time, missing = arc.parse_time(date, clock)
            unknown.update(missing)
            if self.original and (date, clock) == self.original.date_parts:
                time = self.original.time
            self.result = arc.Find(
                self.original.id if self.original else uuid4().hex, key, number("Begegnungen", "encounters"),
                number("Geworfene Bälle", "balls"), gender,
                number("Phase", "phase", True), int(bool(value("Multi-Begegnungen"))),
                number("Multi-Begegnungen", "multi", True), time, arc.EDITIONS.index(value("Edition")),
                value("Gerätename"), self.locations[value("Fundort")], self.random.get(), frozenset(unknown)).validate()
        except ValueError as exc:
            messagebox.showerror("Eingabe prüfen", str(exc), parent=self)
            return
        self.destroy()



class Editor:
    """A working copy bound to one revision, never an arbitrary file path."""
    COLUMNS = (
        ("Pokémon", 148, "Pokémon / Form"), ("Methode", 104, "Methode"),
        ("Typ", 102, None), ("Begegnungen", 108, "Begegnungen"),
        ("Multi", 84, "Multi-Begegnungen"), ("Bälle", 60, "Geworfene Bälle"),
        ("Phase", 60, "Phase"), ("Datum", 110, "Datum"), ("Uhrzeit", 77, "Uhrzeit"),
        ("Edition", 68, "Edition"), ("Gerät", 135, "Gerätename"), ("Fundort", 158, "Fundort"),
        ("Geschlecht", 102, "Geschlecht des Funds"), ("Gesucht", 100, "Gesuchtes Geschlecht"),
    )

    def __init__(self, parent, base, on_save):
        self.parent = parent
        self.base = base
        self.on_save = on_save
        self.revision = None
        self.finds = {}
        self.dirty = False
        self.query = tk.StringVar()
        self.sort_column = None
        self.descending = False
        self.header = tk.Label(parent, bg=BG, fg=GOLD, font=(FONT, 11), anchor="w")
        self.header.pack(fill="x", pady=(0, 8))
        commands = tk.Frame(parent, bg=BG)
        commands.pack(fill="x", pady=(0, 8))
        self.buttons = []
        for text, action in (("Hinzufügen", self.add), ("Bearbeiten", self.edit),
                             ("Löschen", self.delete), ("Verwerfen", self.reload), ("Speichern", self.save)):
            item = button(commands, text, action, text == "Speichern")
            item.pack(side="left", fill="x", expand=True, padx=1)
            self.buttons.append(item)
        filters = tk.Frame(parent, bg=BG)
        filters.pack(fill="x", pady=(0, 8))
        tk.Label(filters, text="Suche", bg=BG, fg=DIM).pack(side="left")
        ttk.Entry(filters, textvariable=self.query, width=23).pack(side="left", padx=8)
        self.category = Picker(filters, self.refresh, width=16)
        self.edition = Picker(filters, self.refresh, width=9)
        self.category.pack(side="left", padx=4)
        self.edition.pack(side="left", padx=4)
        self.category.targets = ("Alle Methoden", *arc.METHODS)
        self.edition.targets = ("US + UM", "US", "UM")
        for picker in (self.category, self.edition):
            picker.confirmed = picker.targets[0]
            picker.cancel()
        self.txt_button = button(filters, "TXT laden", self.load_txt)
        self.txt_button.pack(side="left", padx=4)
        self.pdf_button = button(filters, "PDF exportieren", self.export_pdf, primary=True)
        self.pdf_button.pack(side="left", padx=4)
        self.count = tk.Label(filters, bg=BG, fg=DIM)
        self.count.pack(side="right")
        box = tk.Frame(parent, bg=BG, highlightbackground="#68716d", highlightthickness=1)
        box.pack(fill="both", expand=True)
        self.table = ttk.Treeview(box, show="headings", selectmode="browse",
                                  columns=[col[0] for col in self.COLUMNS])
        for name, width, _ in self.COLUMNS:
            self.table.column(name, width=width, minwidth=40, stretch=False, anchor="center")
            self.table.heading(name, text=name, command=lambda col=name: self.sort(col))
        vertical = ttk.Scrollbar(box, command=self.table.yview)
        horizontal = ttk.Scrollbar(box, command=self.table.xview, orient="horizontal")
        self.table.configure(yscrollcommand=vertical.set, xscrollcommand=horizontal.set)
        vertical.pack(side="right", fill="y")
        horizontal.pack(side="bottom", fill="x")
        self.table.pack(fill="both", expand=True)
        self.table.tag_configure("odd", background="#1b2022")
        self.table.bind("<Double-1>", self.edit_cell)
        self.table.bind("<<TreeviewSelect>>", lambda event: self.enable())
        self.query.trace_add("write", self.refresh)

    def enable(self):
        selected = bool(self.table.selection())
        available = self.revision is not None
        self.txt_button.configure(state="normal" if available and not self.dirty else "disabled")
        self.pdf_button.configure(state="normal" if available else "disabled")
        for item, active in zip(self.buttons, (available, selected, selected, self.dirty, self.dirty)):
            item.configure(state="normal" if active else "disabled")

    def reload(self):
        if self.dirty and not messagebox.askyesno("Änderungen verwerfen", "Ungespeicherte Änderungen verwerfen?",
                                                 default="no", parent=self.parent):
            return
        try:
            revision = library.latest(self.base)
        except (ValueError, OSError) as exc:
            messagebox.showerror("Gesamtarchiv", str(exc), parent=self.parent)
            return
        self.revision = revision
        self.finds = dict(revision.finds) if revision else {}
        self.dirty = False
        self.refresh()

    def export_pdf(self):
        if self.dirty:
            messagebox.showinfo("PDF exportieren", "Bitte speichere zuerst die Änderungen am Gesamtarchiv.",
                                parent=self.parent)
            return
        dialog = tk.Toplevel(self.parent)
        dialog.title("PDF exportieren")
        dialog.transient(self.parent.winfo_toplevel())
        dialog.configure(bg=BG, padx=22, pady=18)
        dialog.resizable(False, False)
        dark = tk.BooleanVar(dialog, value=True)
        tk.Label(dialog, text="GESAMTARCHIV ALS PDF EXPORTIEREN", fg=GOLD, bg=BG,
                 font=(FONT, 13), anchor="w").pack(fill="x")
        tk.Label(dialog, text=f"{len(self.finds)} Funde aus Ultra Sonne und Ultra Mond.\n"
                 "Der Export umfasst auch ausgefilterte Funde.", fg=WHITE, bg=BG,
                 font=(FONT, 10), justify="left", anchor="w").pack(fill="x", pady=14)
        for label, value in (("Dunkel", True), ("Hell · Für den Druck", False)):
            tk.Radiobutton(dialog, text=label, variable=dark, value=value, bg=PANEL, fg=WHITE,
                           selectcolor=BG, activebackground=PANEL, activeforeground=GOLD,
                           anchor="w", font=(FONT, 11), padx=8, pady=6).pack(fill="x", pady=2)

        def save():
            path = filedialog.asksaveasfilename(parent=dialog, title="Gesamtarchiv speichern",
                                                initialfile="SH-Gesamtarchiv.pdf", defaultextension=".pdf",
                                                filetypes=[("PDF-Datei", "*.pdf")], confirmoverwrite=True)
            if not path:
                return
            try:
                output = Path(path)
                if output.suffix.lower() != ".pdf":
                    raise ValueError("Bitte einen Dateinamen mit der Endung .pdf wählen.")
                stamp = datetime.strptime(self.revision.path.parents[1].name[:10], "%Y-%m-%d")
                data = archive_pdf.export(self.finds.values(), stamp.strftime("%d.%m.%Y"), dark.get())
                core.save_bytes(output, data)
            except (OSError, ValueError) as exc:
                messagebox.showerror("PDF exportieren", str(exc), parent=dialog)
                return
            dialog.destroy()
            messagebox.showinfo("PDF exportieren", f"Gesamtarchiv gespeichert:\n{path}", parent=self.parent)

        controls = tk.Frame(dialog, bg=BG)
        controls.pack(fill="x", pady=(16, 0))
        button(controls, "Speichern unter …", save, True).pack(side="right", padx=(6, 0))
        button(controls, "Abbrechen", dialog.destroy).pack(side="right")
        dialog.bind("<Escape>", lambda event: dialog.destroy())
        dialog.grab_set()
        dialog.wait_window()

    def load_txt(self):
        path = filedialog.askopenfilename(parent=self.parent, title="TXT des aktuellen Gesamtarchivs",
                                         filetypes=[("Textdatei", "*.txt")])
        if not path:
            return
        try:
            text = Path(path).read_text(encoding="utf-8-sig")
            finds = arc.decode_txt(text)
            if finds.keys() != self.finds.keys():
                raise ValueError("Die Fund-IDs müssen zum aktuellen Gesamtarchiv passen.")
            for uid, find in finds.items():
                if text.startswith("SH-MANAGER-ARCHIV-1") and find.date_parts == self.finds[uid].date_parts:
                    finds[uid] = replace(find, time=self.finds[uid].time)
        except (OSError, ValueError) as exc:
            messagebox.showerror("TXT prüfen", str(exc), parent=self.parent)
            return
        self.dirty = finds != self.finds
        self.finds = finds
        self.refresh()

    def sort(self, column):
        self.descending = self.sort_column == column and not self.descending
        self.sort_column = column
        for name, _, _ in self.COLUMNS:
            arrow = (" ▼" if self.descending else " ▲") if name == column else ""
            self.table.heading(name, text=name + arrow)
        self.refresh()

    def sort_rows(self, rows):
        if not self.sort_column:
            return rows
        column = self.table["columns"].index(self.sort_column)
        def key(row):
            value = row[1][column]
            if self.sort_column == "Datum":
                return datetime.strptime(value, "%d.%m.%Y")
            if isinstance(value, int):
                return value
            return str(value).casefold().translate(str.maketrans("äöü", "aou"))

        known, missing = [], []
        for row in rows:
            (missing if row[1][column] in ("", "–", "Unbekannt") else known).append(row)
        return sorted(known, key=key, reverse=self.descending) + missing

    def refresh(self, *args):
        chosen = self.table.selection()
        self.table.delete(*self.table.get_children())
        term = normalize(self.query.get())
        rows = []
        for find in self.finds.values():
            method = arc.method(find.key)
            edition = ("–", "US", "UM")[find.edition]
            if self.category.confirmed not in ("Alle Methoden", method) or self.edition.confirmed not in ("US + UM", edition):
                continue
            date, time = find.date_parts
            def number(name, default):
                return "Unbekannt" if name in find.unknown else default
            values = (arc.target_label(find.key), method, "Zufallsfund" if find.random else "Phase" if find.is_phase else "Fund",
                      "–" if find.random else number("encounters", find.encounters), number("multi", find.multi if find.has_multi else "–"),
                      number("balls", find.balls), number("phase", find.phase or "–"), date, time, edition, find.device, arc.display(find.location),
                      arc.GENDERS[find.gender] if find.gender in (1, 2) else "",
                      arc.GENDERS[find.key >> 18] if find.key >> 18 else "")
            if term and term not in normalize(" ".join(map(str, values))):
                continue
            rows.append((find.id, values))
        for count, (uid, values) in enumerate(self.sort_rows(rows)):
            self.table.insert("", "end", iid=uid, values=values, tags=("odd",) if count % 2 else ())
        if chosen and self.table.exists(chosen[0]):
            self.table.selection_set(chosen[0])
        self.count.configure(text=f"{len(rows)} von {len(self.finds)} Funden")
        if self.revision:
            stamp = self.revision.path.parents[1].name[:19].replace("_", " ")
            text = f"Gesamtarchiv USUM · {stamp}" + (" · Ungespeichert" if self.dirty else "")
            if any(find.unknown for find in self.finds.values()):
                text += " · SNF6 · ab 0.6.3"
        else:
            text = "Kein Gesamtarchiv. Zuerst alle sechs Karten zusammenführen."
        self.header.configure(text=text)
        self.enable()

    def add(self):
        self.change(None)

    def edit(self, focus=None):
        if self.table.selection():
            self.change(self.finds[self.table.selection()[0]], focus)

    def edit_cell(self, event):
        if self.table.identify_region(event.x, event.y) == "separator":
            column = self.table.identify_column(event.x)
            if column:
                body = font.Font(root=self.table, font=(FONT, 10))
                heading = font.Font(root=self.table, font=(FONT, 10, "bold"))
                width = heading.measure(self.table.heading(column, "text"))
                for uid in self.table.get_children():
                    width = max(width, body.measure(self.table.set(uid, column)))
                self.table.column(column, width=width + 24)
            return "break"
        if self.table.identify_region(event.x, event.y) != "cell":
            return
        self.table.selection_set(self.table.identify_row(event.y))
        column = int(self.table.identify_column(event.x)[1:]) - 1
        self.edit(self.COLUMNS[column][2])

    def change(self, current, focus=None):
        edition = 2 if self.edition.confirmed == "UM" else 1
        dialog = FindDialog(self.parent, current, edition, focus)
        self.parent.wait_window(dialog)
        if dialog.result is None or dialog.result == current:
            return
        self.finds[dialog.result.id] = dialog.result
        self.dirty = True
        self.refresh()
        if self.table.exists(dialog.result.id):
            self.table.selection_set(dialog.result.id)
            self.table.see(dialog.result.id)

    def delete(self):
        if not self.table.selection():
            return
        uid = self.table.selection()[0]
        if messagebox.askyesno("Fund löschen", f"{arc.target_label(self.finds[uid].key)} aus dem Gesamtarchiv löschen?\n"
                              "Beim nächsten bestätigten Import wird der Fund auch von den Karten entfernt.",
                              default="no", parent=self.parent):
            del self.finds[uid]
            self.dirty = True
            self.refresh()

    def save(self):
        if not self.dirty:
            return True
        try:
            self.revision = self.revision.edit(self.base, list(self.finds.values()))
        except (ValueError, OSError) as exc:
            messagebox.showerror("Gesamtarchiv speichern", str(exc), parent=self.parent)
            return False
        self.dirty = False
        self.refresh()
        self.on_save()
        return True

    def confirm_saved(self):
        if not self.dirty:
            return True
        answer = messagebox.askyesnocancel("Ungespeicherte Änderungen", "Änderungen am Gesamtarchiv speichern?",
                                           parent=self.parent)
        if answer is None:
            return False
        if answer:
            return self.save()
        self.dirty = False
        self.reload()
        return True
