#!/usr/bin/env python3
"""
Date Modifier - change the created, modified and accessed dates of files.

Usage: python DateModifier_EN.py
- Windows: created, modified and last accessed dates are all supported.
- macOS/Linux: modified and accessed dates only (creation date cannot be set via Python).
"""
import os
import sys
import ctypes
import tkinter as tk
from datetime import datetime
from tkinter import ttk, filedialog, messagebox

IS_WINDOWS = sys.platform.startswith("win")


# ---------- Writing dates ----------
def _filetime(dt: datetime):
    """datetime -> Windows FILETIME (100ns since 1601)."""
    from ctypes import wintypes
    ticks = int((dt.timestamp() + 11644473600) * 10_000_000)
    return wintypes.FILETIME(ticks & 0xFFFFFFFF, ticks >> 32)


def set_times_windows(path, dt, created, modified, accessed):
    from ctypes import wintypes, byref
    k32 = ctypes.windll.kernel32
    k32.CreateFileW.restype = wintypes.HANDLE
    k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD,
                                wintypes.HANDLE]
    k32.SetFileTime.argtypes = [wintypes.HANDLE, wintypes.LPVOID,
                                wintypes.LPVOID, wintypes.LPVOID]
    k32.CloseHandle.argtypes = [wintypes.HANDLE]

    FILE_WRITE_ATTRIBUTES = 0x100
    SHARE_ALL = 7
    OPEN_EXISTING = 3
    BACKUP_SEMANTICS = 0x02000000  # required for folders
    handle = k32.CreateFileW(path, FILE_WRITE_ATTRIBUTES, SHARE_ALL, None,
                             OPEN_EXISTING, BACKUP_SEMANTICS, None)
    if handle in (None, wintypes.HANDLE(-1).value):
        raise OSError(f"Cannot open file: {path}")
    try:
        ft = _filetime(dt)
        c = byref(ft) if created else None
        a = byref(ft) if accessed else None
        m = byref(ft) if modified else None
        if not k32.SetFileTime(handle, c, a, m):
            raise ctypes.WinError()
    finally:
        k32.CloseHandle(handle)


def set_times(path, dt, created, modified, accessed):
    if IS_WINDOWS:
        set_times_windows(path, dt, created, modified, accessed)
    else:
        st = os.stat(path)
        ts = dt.timestamp()
        os.utime(path, (ts if accessed else st.st_atime,
                        ts if modified else st.st_mtime))


# ---------- GUI ----------
class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Date Modifier")
        self.geometry("820x560")
        self.minsize(700, 480)
        self.paths = []
        self._build()

    def _build(self):
        pad = {"padx": 8, "pady": 4}

        # File list
        top = ttk.Frame(self)
        top.pack(fill="both", expand=True, **pad)

        bar = ttk.Frame(top)
        bar.pack(fill="x")
        ttk.Button(bar, text="Add files…", command=self.add_files).pack(side="left", padx=2)
        ttk.Button(bar, text="Add folder…", command=self.add_folder).pack(side="left", padx=2)
        self.recursive = tk.BooleanVar(value=True)
        ttk.Checkbutton(bar, text="Include subfolders", variable=self.recursive).pack(side="left", padx=8)
        ttk.Button(bar, text="Remove selected", command=self.remove_selected).pack(side="right", padx=2)
        ttk.Button(bar, text="Clear list", command=self.clear).pack(side="right", padx=2)

        cols = ("path", "modified", "created")
        self.tree = ttk.Treeview(top, columns=cols, show="headings", selectmode="extended")
        self.tree.heading("path", text="File")
        self.tree.heading("modified", text="Modified")
        self.tree.heading("created", text="Created")
        self.tree.column("path", width=440)
        self.tree.column("modified", width=150, anchor="center")
        self.tree.column("created", width=150, anchor="center")
        sb = ttk.Scrollbar(top, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True, pady=6)
        sb.pack(side="right", fill="y", pady=6)

        # Settings
        box = ttk.LabelFrame(self, text="New date and time")
        box.pack(fill="x", **pad)

        now = datetime.now()
        self.v = {
            "year": tk.StringVar(value=str(now.year)),
            "month": tk.StringVar(value=f"{now.month:02d}"),
            "day": tk.StringVar(value=f"{now.day:02d}"),
            "hour": tk.StringVar(value=f"{now.hour:02d}"),
            "min": tk.StringVar(value=f"{now.minute:02d}"),
            "sec": tk.StringVar(value=f"{now.second:02d}"),
        }
        row = ttk.Frame(box)
        row.pack(fill="x", padx=8, pady=6)
        for label, key, w in [("Day", "day", 4), ("Month", "month", 4), ("Year", "year", 6),
                              ("Hour", "hour", 4), ("Min", "min", 4), ("Sec", "sec", 4)]:
            ttk.Label(row, text=label).pack(side="left", padx=(8, 2))
            ttk.Entry(row, textvariable=self.v[key], width=w, justify="center").pack(side="left")
        ttk.Button(row, text="Now", width=5, command=self.set_now).pack(side="left", padx=12)

        opts = ttk.Frame(box)
        opts.pack(fill="x", padx=8, pady=(0, 6))
        self.do_mod = tk.BooleanVar(value=True)
        self.do_acc = tk.BooleanVar(value=True)
        self.do_cre = tk.BooleanVar(value=IS_WINDOWS)
        ttk.Checkbutton(opts, text="Date modified", variable=self.do_mod).pack(side="left", padx=6)
        ttk.Checkbutton(opts, text="Date accessed", variable=self.do_acc).pack(side="left", padx=6)
        cre = ttk.Checkbutton(opts, text="Date created" + ("" if IS_WINDOWS else " (Windows only)"),
                              variable=self.do_cre)
        cre.pack(side="left", padx=6)
        if not IS_WINDOWS:
            cre.state(["disabled"])

        # Action
        act = ttk.Frame(self)
        act.pack(fill="x", **pad)
        self.status = tk.StringVar(value="Add files to begin.")
        ttk.Label(act, textvariable=self.status).pack(side="left")
        ttk.Button(act, text="Apply date", command=self.apply).pack(side="right")

    # ----- list management -----
    def _add_path(self, p):
        p = os.path.abspath(p)
        if p in self.paths or not os.path.exists(p):
            return
        self.paths.append(p)
        try:
            st = os.stat(p)
            mod = datetime.fromtimestamp(st.st_mtime).strftime("%d-%m-%Y %H:%M:%S")
            cre = datetime.fromtimestamp(st.st_ctime).strftime("%d-%m-%Y %H:%M:%S") if IS_WINDOWS else "-"
        except OSError:
            mod = cre = "?"
        self.tree.insert("", "end", iid=p, values=(p, mod, cre))

    def add_files(self):
        for f in filedialog.askopenfilenames(title="Select files"):
            self._add_path(f)
        self._update_status()

    def add_folder(self):
        d = filedialog.askdirectory(title="Select a folder")
        if not d:
            return
        if self.recursive.get():
            for root, _dirs, files in os.walk(d):
                for f in files:
                    self._add_path(os.path.join(root, f))
        else:
            for f in os.listdir(d):
                fp = os.path.join(d, f)
                if os.path.isfile(fp):
                    self._add_path(fp)
        self._update_status()

    def remove_selected(self):
        for iid in self.tree.selection():
            self.tree.delete(iid)
            self.paths.remove(iid)
        self._update_status()

    def clear(self):
        self.tree.delete(*self.tree.get_children())
        self.paths.clear()
        self._update_status()

    def _update_status(self):
        self.status.set(f"{len(self.paths)} file(s) in the list.")

    def set_now(self):
        n = datetime.now()
        for k, val in zip(("year", "month", "day", "hour", "min", "sec"),
                          (n.year, n.month, n.day, n.hour, n.minute, n.second)):
            self.v[k].set(f"{val:02d}" if k != "year" else str(val))

    # ----- apply -----
    def apply(self):
        if not self.paths:
            messagebox.showinfo("No files", "Please add some files first.")
            return
        try:
            dt = datetime(int(self.v["year"].get()), int(self.v["month"].get()),
                          int(self.v["day"].get()), int(self.v["hour"].get()),
                          int(self.v["min"].get()), int(self.v["sec"].get()))
        except ValueError:
            messagebox.showerror("Invalid date", "Please check the date and time you entered.")
            return
        cre, mod, acc = self.do_cre.get(), self.do_mod.get(), self.do_acc.get()
        if not (cre or mod or acc):
            messagebox.showinfo("Nothing selected", "Select at least one date type.")
            return
        if not messagebox.askyesno(
                "Confirm",
                f"Change the date of {len(self.paths)} file(s) to\n"
                f"{dt:%d-%m-%Y %H:%M:%S}?"):
            return

        ok, errors = 0, []
        for p in self.paths:
            try:
                set_times(p, dt, cre, mod, acc)
                ok += 1
                st = os.stat(p)
                self.tree.set(p, "modified", datetime.fromtimestamp(st.st_mtime).strftime("%d-%m-%Y %H:%M:%S"))
                if IS_WINDOWS:
                    self.tree.set(p, "created", datetime.fromtimestamp(st.st_ctime).strftime("%d-%m-%Y %H:%M:%S"))
            except Exception as e:
                errors.append(f"{os.path.basename(p)}: {e}")

        self.status.set(f"Done: {ok} updated, {len(errors)} failed.")
        if errors:
            messagebox.showwarning("Some files failed",
                                   "\n".join(errors[:15]) + ("\n…" if len(errors) > 15 else ""))


if __name__ == "__main__":
    App().mainloop()
