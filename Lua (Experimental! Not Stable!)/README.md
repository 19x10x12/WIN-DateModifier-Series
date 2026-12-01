## This README.md is for the Lua version of the DateModifier!

---

## Requirements:

- Windows 10 or 11 (this version does not work on Mac / Linux)
- Lua (version 5.1 to 5.4)
- IUP for Lua (this is the library that draws the window)

---

## Installation:

1. Download Lua for Windows (search "LuaBinaries" on SourceForge) and unzip it into a folder, for example `C:\Lua`.
2. Download IUP for Lua from `https://sourceforge.net/projects/iup` (pick the Lua files that match your Lua version and 32/64-bit) and unzip the files into the same folder as `lua.exe`.
3. Put `DateModifier.lua` in that same folder too.

---

## How to run:

1. Open the Cmd / Powershell.
2. Enter "cd C:\Lua" (replace "C:\Lua" with the folder where you put the files.)
3. Then enter "lua DateModifier.lua" (depending on your version the file can be called lua54.exe, lua53.exe, etc. In that case enter "lua54 DateModifier.lua".)
4. The Date Modifier window will open. Add your files, pick a date and press "Apply date".

Tip: use "wlua DateModifier.lua" if you don't want the Cmd window to stay open in the background.

---

## Problems?

- "module 'iuplua' not found" means the IUP files are not in the same folder as lua.exe, or they don't match your Lua version / 32-64 bit.
- Nothing happens when you press "Apply date"? Make sure the files are not open in another program and not set to read-only.

1. Dm me on Discord. Username: "19x10x12"
