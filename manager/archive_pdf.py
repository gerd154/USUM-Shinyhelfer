"""A4 archive report using PDF standard fonts and Windows-1252 text."""
from datetime import datetime
import re

import archive as arc


def found_at(find):
    day, clock = find.date_parts
    if not day:
        return datetime.min
    return datetime.strptime(day + " " + (clock or "00:00"), "%d.%m.%Y %H:%M")


def pokemon(find):
    return arc.display(arc.name(find.key)).replace("Reisslaus", "Reißlaus")


def pdf_document(pages):
    # PDF object numbers 1-4 are shared by all pages.
    kids = " ".join(f"{5 + 2*i} 0 R" for i in range(len(pages)))
    objects = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        f"<< /Type /Pages /Count {len(pages)} /Kids [{kids}] >>".encode(),
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Courier /Encoding /WinAnsiEncoding >>",
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Courier-Bold /Encoding /WinAnsiEncoding >>",
    ]
    for page in pages:
        content = page.encode("cp1252")
        number = len(objects) + 2
        objects.append((f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595.28 841.89] "
                        f"/Resources << /Font << /R 3 0 R /B 4 0 R >> >> "
                        f"/Contents {number} 0 R >>").encode())
        objects.append(f"<< /Length {len(content)} >>\nstream\n".encode() + content + b"\nendstream")
    result = bytearray(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n")
    offsets = []
    for number, item in enumerate(objects, 1):
        offsets.append(len(result))
        result.extend(f"{number} 0 obj\n".encode() + item + b"\nendobj\n")
    start = len(result)
    size = len(objects) + 1
    result.extend(f"xref\n0 {size}\n0000000000 65535 f \n".encode())
    for offset in offsets:
        result.extend(f"{offset:010d} 00000 n \n".encode())
    result.extend(f"trailer\n<< /Size {size} /Root 1 0 R >>\nstartxref\n{start}\n%%EOF\n".encode())
    return bytes(result)


def export(finds, stamp, dark):
    funds = sorted(finds, key=found_at, reverse=True)
    total = len(funds)
    page_count = 1 + max(0, (total - 7 + 7) // 8)
    gold = "1 .855 .486" if dark else ".49 .32 .03"
    ink = ".95 .945 .91" if dark else ".07 .09 .1"
    dim = ".71 .75 .745" if dark else ".25 .30 .31"
    edge = ".27 .31 .30" if dark else ".76 .79 .80"
    panel = ".14 .16 .17"
    pages = []
    commands = []

    def text(x, y, value, size=10, color=ink, bold=False, right=False, limit=520):
        value = str(value)
        if not value:
            return
        size = min(size, limit / (.6 * len(value)))
        if right:
            x -= .6 * size * len(value)
        safe = value.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")
        font = "B" if bold else "R"
        commands.append(f"{color} rg BT /{font} {size:.2f} Tf {x:.2f} {842-y:.2f} Td ({safe}) Tj ET")

    def box(x, y, width, height, color):
        commands.append(f"{color} rg {x} {842-y-height} {width} {height} re f")

    def draw_find(index, find, y):
        if dark:
            box(34, y, 527, 67, panel)
        else:
            box(34, y+66, 527, .5, edge)
        box(34, y, 2, 67, gold if find.random or find.is_phase else edge)
        text(46, y+20, f"{index:02}", 10, dim, True, limit=26)
        title = pokemon(find)
        text(78, y+20, title, 15, gold, True, limit=238)
        if find.gender in (1, 2):
            text(88+min(238, len(title)*9), y+20, arc.GENDERS[find.gender], 10, dim)
        method = arc.method(find.key)
        if find.random:
            method = "Zufallsfund"
        elif find.is_phase:
            phase = f" {find.phase}" if find.phase else ""
            method += " / Phasen-Shiny" + phase
        text(549, y+20, method, 11, gold if find.random or find.is_phase else ink, True, True, 167)
        location = arc.display(find.location).replace(" Der ", " der ").replace("Ther-Paradies", "Æther-Paradies")
        device = re.sub(r"^GERAET(\d+)$", r"Gerät \1", find.device)
        info = "   /   ".join(filter(None, (location, arc.EDITIONS[find.edition] if find.edition else "", device)))
        text(46, y+38, info, 10, dim, limit=369)
        text(549, y+38, "  ".join(filter(None, find.date_parts)), 10, dim, right=True)
        x = 46
        for key, label, show in (("encounters", "Begegnungen", not find.random),
                                 ("multi", "Multi", find.has_multi), ("balls", "Bälle", True)):
            if not show or key in find.unknown:
                continue
            text(x, y+55, label, 10, dim)
            x += len(label)*6+7
            value = f"{getattr(find, key):,}".replace(",", ".")
            text(x, y+55, value, 11, ink, True)
            x += len(value)*6.6+27

    start = 0
    for page in range(1, page_count+1):
        commands = []
        first = page == 1
        end = min(total, start + (7 if first else 8))
        if dark:
            box(0, 0, 596, 842, ".067 .078 .082")
        commands.append(f"{gold} rg 42 813 m 44 807 l 50 805 l 44 803 l 42 797 l 40 803 l 34 805 l 40 807 l h f")
        text(58, 41, "SHINYHELFER", 11, gold, True)
        text(561, 41, "ULTRA SONNE   /   ULTRA MOND", 10, dim, True, True)
        for y in (57, 792):
            box(34, y, 527, .6, edge)
        text(34, 96, "Gesamtarchiv" if first else "Funde", 26, ink, True)
        if first:
            names = len({pokemon(f) for f in funds})
            devices = len({f.device for f in funds if f.device})
            text(35, 116, f"{total} Funde   /   {names} Pokémon   /   {devices} Geräte", 11, dim)
            if dark:
                box(34, 139, 527, 66, panel)
            else:
                commands.append(".82 .72 .52 RG .6 w 34 637 527 66 re S")
            for x, label, count in ((49, "ULTRA SONNE", sum(f.edition == 1 for f in funds)),
                                    (224, "ULTRA MOND", sum(f.edition == 2 for f in funds)),
                                    (399, "ZUFALLSFUNDE", sum(f.random for f in funds))):
                text(x, 160, label, 10, dim, True)
                text(x, 190, count, 22, gold, True)
            text(34, 230, "Funde   /   Neueste zuerst" if total else "Noch keine Funde", 12, ink, True)
        else:
            text(35, 116, f"{start+1:02} bis {end:02} von {total}   /   Neueste zuerst", 11, dim)
        for i in range(start, end):
            draw_find(i+1, funds[i], (245 if first else 133)+(i-start)*(77 if first else 80))
        text(34, 812, "Stand  " + stamp if first else "Shinyhelfer", 10, gold)
        text(561, 812, f"{page:02} / {page_count:02}", 11, dim, True, True)
        pages.append("\n".join(commands))
        start = end
    return pdf_document(pages)
