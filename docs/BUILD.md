# Lokaler Build unter Windows

Die beiden Programme lassen sich unabhängig voneinander bauen. Alle Befehle beginnen im Stammverzeichnis des Repositorys. Für den Build werden keine Spielkopien oder persönlichen Daten benötigt.

## Shinyhelfer

Getestet mit devkitARM r68, libctru 2.7.0 und einem 3gxtool für das 3GX-Format 0002. Die Werkzeuge müssen in der devkitPro-Installation verfügbar sein. Das Skript verwendet DEVKITPRO und DEVKITARM oder den Standardpfad C:\devkitPro. Die X11-Schrift ist als font6x10X11.h direkt im Plugin-Quellordner enthalten.

    .\shinyhelfer\Build.ps1

Das Ergebnis liegt in shinyhelfer\USUM.3gx. Die mitgelieferten Tabellen und der Linker-Skriptstand gehören zum Build. Für die Installation dieselbe Datei in beide Titelordner kopieren.

    luma\plugins\00040000001B5000\USUM.3gx
    luma\plugins\00040000001B5100\USUM.3gx

## SH SD-Karten Manager

Getestet mit Python 3.13.7 unter Windows 11. Python mit Tkinter installieren und in PowerShell eine eigene Umgebung anlegen.

    python -m venv .venv
    .\.venv\Scripts\python.exe -m pip install -r .\manager\requirements-build.txt
    .\manager\Build.ps1 -Python (Resolve-Path .\.venv\Scripts\python.exe).Path

Die portable EXE liegt in manager\build\dist. Symbol und Katalog sind eingebettet. Für den Start direkt aus dem Quellcode kann man python .\manager\main.py verwenden. In diesem Fall entsteht der Datenordner neben main.py.

## Prüfung vor der Veröffentlichung

- Den Manager in einem eigenen leeren Ordner starten und den Fenstertitel prüfen.
- Beide 3GX-Dateien im Installations-ZIP byteweise vergleichen.
- Die ZIP im Manager auswählen und die Versionsanzeige kontrollieren. Für Transfers nur Testkarten und eigene Sicherungskopien verwenden.
- Die SHA-256-Werte der veröffentlichten Dateien mit SHA256SUMS.txt vergleichen. Ein erneuter EXE-Build kann andere ZIP-Metadaten enthalten.
