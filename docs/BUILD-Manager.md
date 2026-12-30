# SH SD-Karten Manager 0.9.0

## SH SD-Karten Manager

Getestet mit Python 3.13.7 unter Windows 11. Python mit Tkinter installieren und in PowerShell eine eigene Umgebung anlegen.

    python -m venv .venv
    .\.venv\Scripts\python.exe -m pip install -r .\manager\requirements-build.txt
    .\manager\Build.ps1 -Python (Resolve-Path .\.venv\Scripts\python.exe).Path

Die portable EXE liegt in manager\build\dist. Symbol und Katalog sind eingebettet. Für den Start direkt aus dem Quellcode kann man python .\manager\main.py verwenden. In diesem Fall entsteht der Datenordner neben main.py.


Die PDF-Ausgabe verwendet die Standardschriften Courier und Courier-Bold.
