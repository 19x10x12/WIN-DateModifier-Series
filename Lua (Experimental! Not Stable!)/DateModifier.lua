--[[
  Date Modifier (Lua version)
  Change the created, modified and accessed dates of files.

  Requirements (Windows only):
    - Lua 5.1 - 5.4
    - IUP for Lua (the GUI library): "iuplua" must be loadable with require("iuplua")
    - Windows PowerShell (already built into Windows 10/11)

  Lua itself has no GUI and cannot set file dates, so this script uses
  IUP for the window and a small PowerShell helper (written to your TEMP
  folder) to read and change the file dates.

  Run with:  lua DateModifier.lua     (or wlua DateModifier.lua for no console)
]]

if package.config:sub(1, 1) ~= "\\" then
  print("This script only works on Windows (it needs PowerShell).")
  os.exit(1)
end

local iup = require("iuplua")
iup.SetGlobal("UTF8MODE", "YES")        -- strings are UTF-8
iup.SetGlobal("UTF8MODE_FILE", "YES")   -- file names are UTF-8 too

-- ---------------------------------------------------------------------------
-- PowerShell helper
-- ---------------------------------------------------------------------------
local TEMP = os.getenv("TEMP") or os.getenv("TMP") or "."
local PS1  = TEMP .. "\\datemodifier_helper.ps1"
local LIST = TEMP .. "\\datemodifier_list.txt"

local PS_SCRIPT = [==[
param(
  [string]$Mode,
  [string]$ListFile,
  [string]$Stamp = '',
  [string]$Flags = '',
  [string]$Recurse = '0'
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
$inv = [System.Globalization.CultureInfo]::InvariantCulture
$fmt = 'dd-MM-yyyy HH:mm:ss'
function Fmt($d) { $d.ToString($fmt, $inv) }
$lines = @(Get-Content -LiteralPath $ListFile -Encoding UTF8 | Where-Object { $_ -ne '' })

if ($Mode -eq 'scan') {
  $rec = ($Recurse -eq '1')
  foreach ($folder in $lines) {
    Get-ChildItem -LiteralPath $folder -File -Force -Recurse:$rec -ErrorAction SilentlyContinue | ForEach-Object {
      "{0}`t{1}`t{2}" -f $_.FullName, (Fmt $_.LastWriteTime), (Fmt $_.CreationTime)
    }
  }
}
elseif ($Mode -eq 'info') {
  foreach ($p in $lines) {
    if (Test-Path -LiteralPath $p -PathType Leaf) {
      $i = Get-Item -LiteralPath $p -Force
      "{0}`t{1}`t{2}" -f $i.FullName, (Fmt $i.LastWriteTime), (Fmt $i.CreationTime)
    }
  }
}
elseif ($Mode -eq 'apply') {
  $dt = [datetime]::ParseExact($Stamp, 'yyyy-MM-dd HH:mm:ss', $inv)
  foreach ($p in $lines) {
    try {
      if ($Flags.Contains('C')) { [System.IO.File]::SetCreationTime($p, $dt) }
      if ($Flags.Contains('A')) { [System.IO.File]::SetLastAccessTime($p, $dt) }
      if ($Flags.Contains('M')) { [System.IO.File]::SetLastWriteTime($p, $dt) }
      $i = Get-Item -LiteralPath $p -Force
      "OK`t{0}`t{1}`t{2}" -f $p, (Fmt $i.LastWriteTime), (Fmt $i.CreationTime)
    } catch {
      "ERR`t{0}`t{1}" -f $p, ($_.Exception.Message -replace '[\r\n]+', ' ')
    }
  }
}
]==]

local function write_helper()
  local f = io.open(PS1, "wb")
  if not f then return false end
  f:write(PS_SCRIPT)
  f:close()
  return true
end

-- Runs the helper. `lines` goes into a UTF-8 list file the script reads.
-- Returns a table of output lines (or nil, error message).
local function run_ps(mode, lines, stamp, flags, recurse)
  local f = io.open(LIST, "wb")
  if not f then return nil, "Cannot write to the TEMP folder." end
  f:write(table.concat(lines, "\r\n"), "\r\n")
  f:close()

  -- The outer quotes make cmd.exe keep the inner quotes intact.
  local cmd = string.format(
    '"powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%s" ' ..
    '-Mode %s -ListFile "%s" -Stamp "%s" -Flags "%s" -Recurse "%s" 2>&1"',
    PS1, mode, LIST, stamp or "-", flags or "-", recurse or "0")

  local p = io.popen(cmd, "r")
  if not p then return nil, "Could not start PowerShell." end
  local out = {}
  for line in p:lines() do
    out[#out + 1] = (line:gsub("\r$", ""))
  end
  p:close()
  return out
end

local function split_tabs(line)
  local parts = {}
  for field in (line .. "\t"):gmatch("([^\t]*)\t") do
    parts[#parts + 1] = field
  end
  return parts
end

-- ---------------------------------------------------------------------------
-- Data model
-- ---------------------------------------------------------------------------
local items = {}   -- { {path=, mod=, cre=}, ... }
local known = {}   -- lower-case path -> true (no duplicates)

-- ---------------------------------------------------------------------------
-- GUI controls
-- ---------------------------------------------------------------------------
local MONO = "Courier New, 9"

local btn_files  = iup.button{title = "Add files...",  padding = "10x3"}
local btn_folder = iup.button{title = "Add folder...", padding = "10x3"}
local chk_sub    = iup.toggle{title = "Include subfolders", value = "ON"}
local btn_remove = iup.button{title = "Remove selected", padding = "10x3"}
local btn_clear  = iup.button{title = "Clear list", padding = "10x3"}

local header = iup.label{
  title = string.format("%-19s  |  %-19s  |  %s", "Modified", "Created", "File"),
  font = MONO,
}
local lst = iup.list{
  multiple = "YES", expand = "YES",
  visiblelines = 14, visiblecolumns = 80,
  font = MONO,
}

local function field(cols, maxchars)
  return iup.text{mask = iup.MASK_UINT, visiblecolumns = cols, nc = maxchars}
end
local txt_day, txt_month, txt_year = field(3, 2), field(3, 2), field(5, 4)
local txt_hour, txt_min, txt_sec   = field(3, 2), field(3, 2), field(3, 2)
local btn_now = iup.button{title = "Now", padding = "10x2"}

local chk_mod = iup.toggle{title = "Date modified", value = "ON"}
local chk_acc = iup.toggle{title = "Date accessed", value = "ON"}
local chk_cre = iup.toggle{title = "Date created",  value = "ON"}

local status    = iup.label{title = "Add files to begin.", expand = "HORIZONTAL"}
local btn_apply = iup.button{title = "Apply date", padding = "20x5"}

-- ---------------------------------------------------------------------------
-- Helpers
-- ---------------------------------------------------------------------------
local function refresh_list()
  lst.removeitem = "ALL"
  for _, it in ipairs(items) do
    lst.appenditem = it.mod .. "  |  " .. it.cre .. "  |  " .. it.path
  end
  status.title = string.format("%d file(s) in the list.", #items)
end

local function add_rows(rows)
  for _, line in ipairs(rows) do
    local c = split_tabs(line)
    local looksLikePath = c[1] and (c[1]:match("^%a:[\\/]") or c[1]:match("^\\\\"))
    if #c == 3 and looksLikePath then
      local key = c[1]:lower()
      if not known[key] then
        known[key] = true
        items[#items + 1] = {path = c[1], mod = c[2], cre = c[3]}
      end
    end
  end
  refresh_list()
end

local function set_status(text)
  status.title = text
  iup.Flush()
end

local function set_now()
  local t = os.date("*t")
  txt_day.value   = string.format("%02d", t.day)
  txt_month.value = string.format("%02d", t.month)
  txt_year.value  = string.format("%04d", t.year)
  txt_hour.value  = string.format("%02d", t.hour)
  txt_min.value   = string.format("%02d", t.min)
  txt_sec.value   = string.format("%02d", t.sec)
end

local function days_in_month(y, m)
  if m == 2 then
    local leap = (y % 4 == 0) and (y % 100 ~= 0 or y % 400 == 0)
    return leap and 29 or 28
  end
  return ({31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31})[m]
end

-- Returns "yyyy-MM-dd HH:mm:ss" or nil when the input is invalid.
local function read_stamp()
  local d, mo, y = tonumber(txt_day.value), tonumber(txt_month.value), tonumber(txt_year.value)
  local h, mi, s = tonumber(txt_hour.value), tonumber(txt_min.value), tonumber(txt_sec.value)
  if not (d and mo and y and h and mi and s) then return nil end
  if y < 1601 or y > 9999 or mo < 1 or mo > 12 then return nil end
  if d < 1 or d > days_in_month(y, mo) then return nil end
  if h > 23 or mi > 59 or s > 59 then return nil end
  return string.format("%04d-%02d-%02d %02d:%02d:%02d", y, mo, d, h, mi, s)
end

local function confirm(title, text)
  local dlg = iup.messagedlg{dialogtype = "QUESTION", buttons = "YESNO", title = title, value = text}
  dlg:popup(iup.CENTER, iup.CENTER)
  local yes = (dlg.buttonresponse == "1")
  dlg:destroy()
  return yes
end

-- ---------------------------------------------------------------------------
-- Callbacks
-- ---------------------------------------------------------------------------
function btn_files:action()
  local dlg = iup.filedlg{
    dialogtype = "OPEN", title = "Select files",
    multiplefiles = "YES", extfilter = "All files|*.*|",
  }
  dlg:popup(iup.CENTER, iup.CENTER)
  local cancelled = (dlg.status == "-1")
  local value = dlg.value
  dlg:destroy()
  if cancelled or not value or value == "" then return iup.DEFAULT end

  local parts = {}
  for part in (value .. "|"):gmatch("([^|]*)|") do
    if part ~= "" then parts[#parts + 1] = part end
  end

  local paths = {}
  if #parts == 1 then
    paths[1] = parts[1]
  elseif #parts > 1 then
    local dir = (parts[1]:gsub("[\\/]+$", ""))
    for i = 2, #parts do paths[#paths + 1] = dir .. "\\" .. parts[i] end
  end
  if #paths == 0 then return iup.DEFAULT end

  set_status("Reading file dates...")
  local rows, err = run_ps("info", paths)
  if not rows then iup.Message("Error", err) return iup.DEFAULT end
  add_rows(rows)
  return iup.DEFAULT
end

function btn_folder:action()
  local dlg = iup.filedlg{dialogtype = "DIR", title = "Select a folder"}
  dlg:popup(iup.CENTER, iup.CENTER)
  local cancelled = (dlg.status == "-1")
  local folder = dlg.value
  dlg:destroy()
  if cancelled or not folder or folder == "" then return iup.DEFAULT end

  set_status("Scanning folder...")
  local rows, err = run_ps("scan", {folder}, nil, nil, chk_sub.value == "ON" and "1" or "0")
  if not rows then iup.Message("Error", err) return iup.DEFAULT end
  add_rows(rows)
  return iup.DEFAULT
end

function btn_remove:action()
  local sel = lst.value or ""
  for i = #sel, 1, -1 do
    if sel:sub(i, i) == "+" and items[i] then
      known[items[i].path:lower()] = nil
      table.remove(items, i)
    end
  end
  refresh_list()
  return iup.DEFAULT
end

function btn_clear:action()
  items, known = {}, {}
  refresh_list()
  return iup.DEFAULT
end

function btn_now:action()
  set_now()
  return iup.DEFAULT
end

function btn_apply:action()
  if #items == 0 then
    iup.Message("No files", "Please add one or more files first.")
    return iup.DEFAULT
  end

  local stamp = read_stamp()
  if not stamp then
    iup.Message("Invalid date", "Please check the date and time you entered.")
    return iup.DEFAULT
  end

  local flags = (chk_cre.value == "ON" and "C" or "") ..
                (chk_acc.value == "ON" and "A" or "") ..
                (chk_mod.value == "ON" and "M" or "")
  if flags == "" then
    iup.Message("Nothing selected", "Select at least one date type.")
    return iup.DEFAULT
  end

  local pretty = string.format("%s-%s-%s %s", stamp:sub(9, 10), stamp:sub(6, 7),
                               stamp:sub(1, 4), stamp:sub(12))
  if not confirm("Confirm", string.format("Change the date of %d file(s) to\n%s?", #items, pretty)) then
    return iup.DEFAULT
  end

  local paths = {}
  for i, it in ipairs(items) do paths[i] = it.path end

  set_status("Applying date...")
  local rows, err = run_ps("apply", paths, stamp, flags)
  if not rows then iup.Message("Error", err) return iup.DEFAULT end

  local byPath = {}
  for _, it in ipairs(items) do byPath[it.path] = it end

  local ok, errors = 0, {}
  for _, line in ipairs(rows) do
    local c = split_tabs(line)
    if c[1] == "OK" and #c == 4 and byPath[c[2]] then
      byPath[c[2]].mod, byPath[c[2]].cre = c[3], c[4]
      ok = ok + 1
    elseif c[1] == "ERR" and #c >= 3 then
      errors[#errors + 1] = (c[2]:match("[^\\/]+$") or c[2]) .. ": " .. c[3]
    end
  end
  if ok == 0 and #errors == 0 and #rows > 0 then
    errors[1] = "PowerShell said: " .. rows[1]
  end

  refresh_list()
  status.title = string.format("Done: %d updated, %d failed.", ok, #errors)
  if #errors > 0 then
    local shown = {}
    for i = 1, math.min(15, #errors) do shown[i] = errors[i] end
    iup.Message("Some files failed", table.concat(shown, "\n") .. (#errors > 15 and "\n..." or ""))
  end
  return iup.DEFAULT
end

-- ---------------------------------------------------------------------------
-- Layout
-- ---------------------------------------------------------------------------
local top_bar = iup.hbox{
  btn_files, btn_folder, chk_sub, iup.fill{}, btn_remove, btn_clear,
  gap = 6, alignment = "ACENTER",
}

local date_row = iup.hbox{
  iup.label{title = "Day"},   txt_day,
  iup.label{title = "Month"}, txt_month,
  iup.label{title = "Year"},  txt_year,
  iup.label{title = "Hour"},  txt_hour,
  iup.label{title = "Min"},   txt_min,
  iup.label{title = "Sec"},   txt_sec,
  btn_now,
  gap = 8, alignment = "ACENTER",
}

local type_row = iup.hbox{chk_mod, chk_acc, chk_cre, gap = 16}

local date_frame = iup.frame{
  iup.vbox{date_row, type_row, gap = 10, margin = "10x8"},
  title = "New date and time",
}

local bottom_bar = iup.hbox{status, btn_apply, alignment = "ACENTER"}

local main = iup.dialog{
  iup.vbox{top_bar, header, lst, date_frame, bottom_bar, gap = 8, margin = "12x10"},
  title = "Date Modifier",
  size = "HALFxHALF",
}

-- ---------------------------------------------------------------------------
-- Start
-- ---------------------------------------------------------------------------
if not write_helper() then
  iup.Message("Error", "Cannot write the helper script to:\n" .. TEMP)
  return
end

set_now()
main:showxy(iup.CENTER, iup.CENTER)
iup.MainLoop()
iup.Close()
