# USUM Shinyhelfer – automatischer Pokémon Shiny-Zähler für Nintendo 3DS / Automatic Shiny Hunting Counter

> **Wichtig / Important:** Der Shinyhelfer und der SH SD-Karten Manager sind ausschließlich auf Deutsch verfügbar. Der Shinyhelfer wurde ausschließlich mit der deutschen Version 1.0 von Pokémon Ultrasonne und Ultramond getestet. Andere Sprachfassungen sowie Spielupdates 1.1 und 1.2 wurden nicht freigegeben. Der Hardwaretest von Shinyhelfer 0.7.3 steht noch aus.
>
> Both tools are available in German only. The plugin has only been tested with the German version 1.0 of Pokémon Ultra Sun and Ultra Moon. Other languages and game updates 1.1/1.2 are not supported or validated for this release. Hardware testing of plugin 0.7.3 is still pending.

## Shiny-Jagden direkt auf dem 3DS zählen

Der USUM Shinyhelfer ist ein kostenloses, unabhängiges 3GX-Plugin für Pokémon Ultrasonne und Ultramond. Er zählt Begegnungen automatisch auf dem Nintendo 3DS, dokumentiert SOS-Ketten und Softresets und hilft dir, Shiny-Funde zu archivieren. Der optionale SH SD-Karten Manager für Windows unterstützt Installation, Sicherungen und das Zusammenführen der Archive mehrerer Konsolen.

[Projektwebsite](https://gerd154.github.io/USUM-Shinyhelfer/) · [English website](https://gerd154.github.io/USUM-Shinyhelfer/en/) · [Downloads und Alpha-Releases](https://github.com/gerd154/USUM-Shinyhelfer/releases) · [English overview](#english-overview) · [Installationsanleitung](docs/Shinyhelfer.txt)

## English overview

USUM Shinyhelfer is an automatic encounter counter and shiny hunting tracker for Pokémon Ultra Sun and Ultra Moon (USUM) on Nintendo 3DS. It runs directly on a Luma3DS console with the 3GX plugin loader enabled. Track SOS chains, wild encounters, legendary and Ultra Beast encounters across soft resets, and static or gift hunts (alpha). Archive shiny finds, review hunt statistics and use optional shiny alerts and reset protection.

The optional Windows SH SD Card Manager installs the plugin, backs up data, combines archives from up to six devices, and exports archives to PDF. **German-only software; only German USUM version 1.0 has been tested.** This is a public alpha, not a fully validated release. The optional force-shiny test mode alters the game; keep it off for regular hunts. Back up your game saves and SD card before installation.

[Plugin release 0.7.3](https://github.com/gerd154/USUM-Shinyhelfer/releases/tag/shinyhelfer-0.7.3-manager-0.8.0-alpha.1) · [Windows manager 0.9.0](https://github.com/gerd154/USUM-Shinyhelfer/releases/tag/manager-0.9.0-alpha.1) · [Report an issue](https://github.com/gerd154/USUM-Shinyhelfer/issues)

Die meisten Ideen für den Shinyhelfer und den SH SD-Karten Manager stammen von bERNI. OpenAI Codex übernahm die technische Umsetzung beider Programme. bERNI leitete das Projekt und testete die Funktionen auf echter Hardware.

## Projektlizenz

Die eigenen Projektteile von bERNI dürfen kostenlos genutzt, verändert und unter den Bedingungen der [Projektlizenz](LICENSE.md) nichtkommerziell weitergegeben werden. Die Originalquelle muss genannt werden. Bei der Weitergabe einer ausführbaren Fassung muss der passende Quellcode kostenlos verfügbar sein. Die Rechte an Drittkomponenten und die Herkunft der Spieldaten sind separat dokumentiert.

## Downloads

**Öffentlicher Alpha-Test.** In [Releases](https://github.com/gerd154/USUM-Shinyhelfer/releases) die gewünschte Datei unter **Assets** auswählen. Vor der Installation den Spielstand im Spiel speichern und die SD-Kartendaten sichern. Bei einem Fehler bitte Edition, Gerätemodell, Version und die Schritte bis zum Fehler angeben. Persönliche Daten und Spielstände gehören nicht in Fehlerberichte.

| Programm | Datei | Einsatz |
| --- | --- | --- |
| Shinyhelfer 0.7.3 | [USUM-Shinyhelfer-0.7.3-Testfassung.zip](https://github.com/gerd154/USUM-Shinyhelfer/releases/tag/shinyhelfer-0.7.3-manager-0.8.0-alpha.1) | Gemeinsames Plugin für beide Editionen |
| SH SD-Karten Manager 0.9.0 | [SH-SD-Karten-Manager-0.9.0-Windows.zip](https://github.com/gerd154/USUM-Shinyhelfer/releases/tag/manager-0.9.0-alpha.1) | Portable Windows-Anwendung mit Archiv-Editor |

## Shinyhelfer auf dem 3DS

Voraussetzungen sind ein 3DS mit Luma3DS, aktiviertem 3GX-Plugin-Loader und der deutschen Spielversion 1.0. Die Spielupdates 1.1 und 1.2 sind für diese Fassung nicht freigegeben.

1. Im Spiel speichern, die Konsole ausschalten und den Inhalt der SD-Karte sichern.
2. Den Ordner **luma** aus der Shinyhelfer-ZIP in das Stammverzeichnis der SD-Karte kopieren. Bei einer Aktualisierung die alte USUM.3gx ersetzen. Beide Titelordner verwenden dieselbe Plugin-Datei.
3. Das Spiel starten und mit **Steuerkreuz hoch + B** das Menü öffnen. Im Kopf die Edition und die Version prüfen.
4. Unter **ZIEL** eine Jagdmethode wählen. Für eine Legende unter **ULTRAPFORTE** zu **LEGENDEN** wechseln. Bei **WILDE POKEMON** und **SOS** stehen die manuelle Suche und eine Liste für den erkannten Standort zur Verfügung.
5. Mit **AUTO-ZIEL** den nächsten geeigneten Gegner als Ziel übernehmen. Bei SOS zählt der erste Rufer nicht als Helfer. Wenn du das Ziel schon kennst, kannst du es selbst auswählen.
6. Nach dem Fang **SHINY GEFUNDEN** wählen und die Angaben bestätigen. Im **ARCHIV** öffnet A die Optionen. Unter **STATISTIK** mit L/R oder Links/Rechts zu **GERAETE** blättern und mit A zum letzten Fund springen.

Der Shinyhelfer unterstützt Jagden auf mehrere Geräte mit manueller Standübernahme, eine Kurzliste laufender Jagden, Phasen- und Zufallsfunde, den Shiny-Ton, Warnungen und einen Softreset-Schutz. Die Kategorie **STATISCH – ALPHA** enthält auch Starter und Geschenke. Der optionale Testmodus **SHINYS ERZWINGEN** ändert das Verhalten des Spiels. Für reguläre Jagden sollte er ausgeschaltet bleiben.

[Anleitung, Installation und Tests](docs/Shinyhelfer.txt) · [Changelog](docs/CHANGELOG-Shinyhelfer.txt)

## SH SD-Karten Manager unter Windows

1. Das Manager-ZIP entpacken und die EXE in einem beschreibbaren Ordner auf dem PC starten. Der Manager legt dort **Shinyhelfer-Daten** an. Beim Umzug den Ordner zusammen mit der EXE kopieren.
2. Die SD-Karte mit Luma3DS einlegen und unter **GERÄTE** zuordnen. Bis zu sechs Geräte sind möglich. Der Manager erkennt die Karte anhand der Windows-Volumenkennung.
3. Für eine Installation die gemeinsame ZIP wählen. Im **Serienlauf** Aufgaben und Geräte auswählen. Die Karten einzeln einlegen und jeweils die bestätigte Freigabe abwarten.
4. Zum Zusammenführen **Sammeln und anschließend verteilen** wählen. Das letzte Gesamtarchiv bleibt die Grundlage. Im integrierten Editor gespeicherte Änderungen und Löschungen haben Vorrang. Beim zweiten Durchlauf wird die neue Fassung nach Bestätigung auf die ausgewählten Karten übertragen.
5. Beim Verteilen von Spielständen den zu kopierenden Ordner wählen. Die Vorschau zeigt die Zielpfade. Originale werden vor dem Ersetzen gesichert.

[Anleitung für den Manager](docs/SD-Karten-Manager.txt) · [Änderungen in 0.9.0](docs/CHANGELOG-Manager.md)

## Teststand

Der Shinyhelfer wurde auf Old 3DS, Old 3DS XL und New 3DS XL eingesetzt. Die Checkliste für Version 0.7.2 wurde in beiden Editionen bestätigt. Die neue X11-Schrift in Version 0.7.3 wurde in beiden ARM-Simulationen geprüft. Der Hardwaretest von 0.7.3 steht noch aus. Der Manager 0.9.0 wurde unter Windows mit simulierten SD-Karten geprüft; beide PDF-Varianten wurden geprüft. Der Praxistest mit echten Karten und der Ausdruck stehen noch aus.

## Entwicklung

[Build-Anleitung für beide Programme](docs/BUILD.md) · [Datenherkunft](docs/DATENHERKUNFT.md) · [Quellen und Drittkomponenten](THIRD-PARTY.md)

## Fanprojekt und Rechte an Pokémon-Daten

USUM Shinyhelfer und SH SD-Karten Manager sind ein unabhängiges, kostenloses Fanprojekt von bERNI. Die Rechte an den zugrunde liegenden Pokémon-Spieldaten, Namen, Figuren und Marken verbleiben bei den jeweiligen Rechteinhabern, darunter The Pokémon Company, GAME FREAK inc., Nintendo und Creatures Inc. Die Projektlizenz gilt ausschließlich für die eigenen Projektteile. Das Fanprojekt ist kein offizielles Produkt dieser Unternehmen.
