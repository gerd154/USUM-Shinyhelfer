"""Windows safe removal of the selected removable medium only."""
from contextlib import contextmanager
import ctypes as ct
from ctypes import wintypes as wt
from pathlib import Path

import manager

kernel = ct.WinDLL("kernel32", use_last_error=True)
kernel.CreateFileW.restype = wt.HANDLE
kernel.CreateFileW.argtypes = (wt.LPCWSTR, wt.DWORD, wt.DWORD, wt.LPVOID, wt.DWORD, wt.DWORD, wt.HANDLE)
kernel.CloseHandle.argtypes = (wt.HANDLE,)
kernel.DeviceIoControl.argtypes = (wt.HANDLE, wt.DWORD, wt.LPVOID, wt.DWORD, wt.LPVOID, wt.DWORD,
                                   ct.POINTER(wt.DWORD), wt.LPVOID)
FSCTL_LOCK_VOLUME = 0x90018
IOCTL_STORAGE_EJECT_MEDIA = 0x2D4808


class VolumeBusy(OSError):
    """Only a failed volume lock may be retried automatically."""


@contextmanager
def volume_handle(root):
    # Read access suffices for the storage eject request. Do not request
    # raw disk write permission or remove the parent USB device.
    handle = kernel.CreateFileW("\\\\.\\" + root.drive, 0x80000000, 7, None, 3, 0, None)
    if handle == wt.HANDLE(-1).value:
        raise ct.WinError(ct.get_last_error())
    try:
        yield handle
    finally:
        # Closing the handle also releases the volume lock on a failed eject.
        kernel.CloseHandle(handle)


def control(handle, code):
    returned = wt.DWORD()
    if not kernel.DeviceIoControl(handle, code, None, 0, None, 0, ct.byref(returned), None):
        error = ct.get_last_error()
        if error in (32, 33, 170) or (code == FSCTL_LOCK_VOLUME and error == 5):
            detail = "Die Karte ist belegt oder Windows verweigert die Sperre. Geöffnete Dateien und Explorer-Fenster schließen."
        elif error in (1, 50):
            detail = "Der Kartenleser unterstützt diesen Auswurf nicht."
        else:
            detail = ct.FormatError(error).strip()
        message = f"{detail}\nWindows-Fehler {error}. Bitte erneut versuchen."
        if code == FSCTL_LOCK_VOLUME and error in (5, 32, 33, 170):
            raise VolumeBusy(message)
        raise OSError(message)


def eject(root, identity):
    root = Path(root)
    if root != Path(root.anchor) or kernel.GetDriveTypeW(str(root)) != 2:
        raise ValueError("Nur ein Wechseldatenträger kann ausgeworfen werden.")
    with volume_handle(root) as handle:
        if manager.volume_id(root) != identity:
            raise ValueError("Andere SD-Karte eingelegt. Bitte die Auswahl prüfen.")
        # The lock flushes cached writes and fails if a file is still open.
        # A failed lock must never be followed by a forced dismount.
        control(handle, FSCTL_LOCK_VOLUME)
        control(handle, IOCTL_STORAGE_EJECT_MEDIA)
