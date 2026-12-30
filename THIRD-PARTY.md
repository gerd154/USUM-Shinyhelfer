# Quellen und Drittkomponenten

- [devkitPro/libctru](https://github.com/devkitPro/libctru) und devkitARM für den ARM-Build. Der Build benötigt zusätzlich 3gxtool. Die Werkzeuge selbst sind separat zu installieren.
- Die Menüschrift [X11 Misc Fixed 6×10](https://github.com/olikraus/u8g2/blob/master/tools/font/bdf/6x10.bdf) ist in der BDF-Datei als Public Domain gekennzeichnet. Die Zeichen wurden aus der Unicode-Fassung in die CP437-Belegung des Plugins übertragen. Die [Schrifttabelle](shinyhelfer/font6x10X11.h) enthält die verwendeten Glyphen und den Herkunftshinweis. [Hintergrund zu X11 Misc Fixed](https://www.cl.cam.ac.uk/~mgk25/ucs-fonts.html)
- Der Windows-Manager enthält Komponenten aus [Python](https://www.python.org/), Tk und [PyInstaller](https://pyinstaller.org/). [Python-Lizenz](third_party/Python-LICENSE.txt) · [Tk](third_party/Tk-license.terms) · [PyInstaller](third_party/PyInstaller-COPYING.txt). Die Windows-Laufzeitbibliotheken stammen aus der verwendeten Python-Installation.
- [Datenherkunft und Abgleich](docs/DATENHERKUNFT.md) beschreibt die lokalen Spieltabellen, die Projektregeln und die externen Quellen für Shinyhelfer und Manager. Die Geschlechtsgruppen in archive.py beruhen auf den [Artendaten von PokéAPI](https://github.com/PokeAPI/pokeapi/blob/master/data/v2/csv/pokemon_species.csv). Siehe auch [PokéAPI-Lizenz](https://github.com/PokeAPI/pokeapi/blob/master/LICENSE.md).
- [PokeReader](https://github.com/zaksabeast/PokeReader) diente während der Entwicklung als Referenz für den Anzeige- und Eingabepfad.

Die jeweils eingebundenen Komponenten behalten ihre eigenen Lizenzbedingungen. Die hier aufgeführten Lizenztexte sind keine pauschale Lizenz für die Projektdateien.
