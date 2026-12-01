#define UNICODE
#define _UNICODE
#define _WIN32_IE 0x0500

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

enum {
    ID_BTN_ADD_FILES = 101,
    ID_BTN_ADD_FOLDER,
    ID_CHK_RECURSIVE,
    ID_BTN_REMOVE,
    ID_BTN_CLEAR,
    ID_BTN_THEMES,
    ID_LISTVIEW,
    ID_EDIT_DAY,
    ID_EDIT_MONTH,
    ID_EDIT_YEAR,
    ID_EDIT_HOUR,
    ID_EDIT_MIN,
    ID_EDIT_SEC,
    ID_BTN_NOW,
    ID_CHK_MOD,
    ID_CHK_ACC,
    ID_CHK_CRE,
    ID_BTN_APPLY,
    ID_LBL_STATUS,
    ID_MENU_LIGHT = 201,
    ID_MENU_DARK = 202
};

HWND hMainWnd, hList, hChkRec, hEditDay, hEditMonth, hEditYear, hEditHour, hEditMin, hEditSec;
HWND hChkMod, hChkAcc, hChkCre, hStatus, hBtnThemes;
std::vector<std::wstring> g_paths;
HFONT hFont;

bool g_darkMode = false;
HBRUSH hBrushDarkBg = NULL;
HBRUSH hBrushDarkEdit = NULL;
HBRUSH hBrushLightBg = NULL;

const COLORREF DARK_BG = RGB(32, 32, 32);
const COLORREF DARK_EDIT = RGB(45, 45, 45);
const COLORREF DARK_TEXT = RGB(240, 240, 240);

std::wstring FormatFileTime(const FILETIME& ftUtc) {
    FILETIME ftLocal;
    SYSTEMTIME st;
    if (FileTimeToLocalFileTime(&ftUtc, &ftLocal) && FileTimeToSystemTime(&ftLocal, &st)) {
        wchar_t buf[64];
        swprintf_s(buf, L"%02d-%02d-%04d %02d:%02d:%02d",
                   st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute, st.wSecond);
        return buf;
    }
    return L"?";
}

void UpdateStatus() {
    wchar_t buf[128];
    swprintf_s(buf, L"%zu file(s) in the list.", g_paths.size());
    SetWindowTextW(hStatus, buf);
}

void SetNow() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[16];
    swprintf_s(buf, L"%02d", st.wDay);    SetWindowTextW(hEditDay, buf);
    swprintf_s(buf, L"%02d", st.wMonth);  SetWindowTextW(hEditMonth, buf);
    swprintf_s(buf, L"%04d", st.wYear);   SetWindowTextW(hEditYear, buf);
    swprintf_s(buf, L"%02d", st.wHour);   SetWindowTextW(hEditHour, buf);
    swprintf_s(buf, L"%02d", st.wMinute); SetWindowTextW(hEditMin, buf);
    swprintf_s(buf, L"%02d", st.wSecond); SetWindowTextW(hEditSec, buf);
}

static BOOL CALLBACK ThemeChildProc(HWND child, LPARAM lParam) {
    bool dark = (lParam != 0);
    wchar_t cls[32] = { 0 };
    GetClassNameW(child, cls, 32);

    if (_wcsicmp(cls, L"Edit") == 0)
        SetWindowTheme(child, dark ? L"DarkMode_CFD" : NULL, NULL);
    else
        SetWindowTheme(child, dark ? L"DarkMode_Explorer" : NULL, NULL);

    InvalidateRect(child, NULL, TRUE);
    return TRUE;
}

void ApplyTheme(HWND hwnd, bool dark) {
    g_darkMode = dark;
    BOOL useDark = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));

    if (dark) {
        ListView_SetBkColor(hList, DARK_EDIT);
        ListView_SetTextBkColor(hList, DARK_EDIT);
        ListView_SetTextColor(hList, DARK_TEXT);
    } else {
        ListView_SetBkColor(hList, RGB(255, 255, 255));
        ListView_SetTextBkColor(hList, RGB(255, 255, 255));
        ListView_SetTextColor(hList, RGB(0, 0, 0));
    }

    EnumChildWindows(hwnd, ThemeChildProc, (LPARAM)(dark ? 1 : 0));

    // Column header of the list view (set separately, after the enumeration)
    HWND hHeader = ListView_GetHeader(hList);
    SetWindowTheme(hHeader, dark ? L"DarkMode_ItemsView" : NULL, NULL);
    InvalidateRect(hHeader, NULL, TRUE);

    InvalidateRect(hwnd, NULL, TRUE);
}

void AddPath(const std::wstring& rawPath) {
    wchar_t fullPath[MAX_PATH];
    if (!GetFullPathNameW(rawPath.c_str(), MAX_PATH, fullPath, NULL)) return;
    std::wstring p = fullPath;

    if (std::find(g_paths.begin(), g_paths.end(), p) != g_paths.end()) return;

    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fad)) return;
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return;

    g_paths.push_back(p);

    std::wstring modStr = FormatFileTime(fad.ftLastWriteTime);
    std::wstring creStr = FormatFileTime(fad.ftCreationTime);

    LVITEMW item = { 0 };
    item.mask = LVIF_TEXT;
    item.iItem = (int)g_paths.size() - 1;
    item.pszText = (LPWSTR)p.c_str();
    int idx = ListView_InsertItem(hList, &item);
    ListView_SetItemText(hList, idx, 1, (LPWSTR)modStr.c_str());
    ListView_SetItemText(hList, idx, 2, (LPWSTR)creStr.c_str());
}

void ScanFolder(const std::wstring& folder, bool recursive) {
    std::wstring search = folder + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(search.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring full = folder + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (recursive) ScanFolder(full, true);
        } else {
            AddPath(full);
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
}

void OnAddFiles(HWND hwnd) {
    const DWORD BUF_SIZE = 65536;
    std::vector<wchar_t> buf(BUF_SIZE, 0);

    OPENFILENAMEW ofn = { 0 };
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"All files (*.*)\0*.*\0";
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = BUF_SIZE;
    ofn.lpstrTitle = L"Select files";
    ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameW(&ofn)) {
        wchar_t* ptr = buf.data();
        std::wstring dir = ptr;
        ptr += dir.length() + 1;

        if (*ptr == 0) {
            AddPath(dir);
        } else {
            while (*ptr) {
                std::wstring file = ptr;
                AddPath(dir + L"\\" + file);
                ptr += file.length() + 1;
            }
        }
        UpdateStatus();
    }
}

void OnAddFolder(HWND hwnd) {
    BROWSEINFOW bi = { 0 };
    bi.hwndOwner = hwnd;
    bi.lpszTitle = L"Select a folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH];
        if (SHGetPathFromIDListW(pidl, path)) {
            bool rec = (SendMessageW(hChkRec, BM_GETCHECK, 0, 0) == BST_CHECKED);
            ScanFolder(path, rec);
            UpdateStatus();
        }
        CoTaskMemFree(pidl);
    }
}

void OnRemoveSelected() {
    for (int i = ListView_GetItemCount(hList) - 1; i >= 0; --i) {
        if (ListView_GetItemState(hList, i, LVIS_SELECTED) & LVIS_SELECTED) {
            ListView_DeleteItem(hList, i);
            g_paths.erase(g_paths.begin() + i);
        }
    }
    UpdateStatus();
}

void OnClear() {
    ListView_DeleteAllItems(hList);
    g_paths.clear();
    UpdateStatus();
}

void OnThemesButton(HWND hwnd) {
    RECT rc;
    GetWindowRect(hBtnThemes, &rc);
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING | (!g_darkMode ? MF_CHECKED : 0), ID_MENU_LIGHT, L"Light Mode");
    AppendMenuW(hMenu, MF_STRING | (g_darkMode ? MF_CHECKED : 0), ID_MENU_DARK, L"Dark Mode");
    TrackPopupMenu(hMenu, TPM_RIGHTALIGN | TPM_TOPALIGN, rc.right, rc.bottom, 0, hwnd, NULL);
    DestroyMenu(hMenu);
}

void OnApply(HWND hwnd) {
    if (g_paths.empty()) {
        MessageBoxW(hwnd, L"Please add one or more files first.", L"No files", MB_OK | MB_ICONWARNING);
        return;
    }

    wchar_t bD[16], bM[16], bY[16], bH[16], bMin[16], bS[16];
    GetWindowTextW(hEditDay, bD, 16);
    GetWindowTextW(hEditMonth, bM, 16);
    GetWindowTextW(hEditYear, bY, 16);
    GetWindowTextW(hEditHour, bH, 16);
    GetWindowTextW(hEditMin, bMin, 16);
    GetWindowTextW(hEditSec, bS, 16);

    SYSTEMTIME st = { 0 };
    st.wDay = (WORD)_wtoi(bD);
    st.wMonth = (WORD)_wtoi(bM);
    st.wYear = (WORD)_wtoi(bY);
    st.wHour = (WORD)_wtoi(bH);
    st.wMinute = (WORD)_wtoi(bMin);
    st.wSecond = (WORD)_wtoi(bS);

    FILETIME ftLocal, ftUtc;
    if (!SystemTimeToFileTime(&st, &ftLocal) || !LocalFileTimeToFileTime(&ftLocal, &ftUtc)) {
        MessageBoxW(hwnd, L"Invalid date or time entered!", L"Error", MB_OK | MB_ICONERROR);
        return;
    }

    bool doMod = (SendMessageW(hChkMod, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool doAcc = (SendMessageW(hChkAcc, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool doCre = (SendMessageW(hChkCre, BM_GETCHECK, 0, 0) == BST_CHECKED);

    int success = 0, failed = 0;
    for (size_t i = 0; i < g_paths.size(); ++i) {
        HANDLE hFile = CreateFileW(g_paths[i].c_str(), FILE_WRITE_ATTRIBUTES,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (hFile != INVALID_HANDLE_VALUE) {
            if (SetFileTime(hFile, doCre ? &ftUtc : NULL, doAcc ? &ftUtc : NULL, doMod ? &ftUtc : NULL)) {
                success++;
            } else {
                failed++;
            }
            CloseHandle(hFile);
        } else {
            failed++;
        }

        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (GetFileAttributesExW(g_paths[i].c_str(), GetFileExInfoStandard, &fad)) {
            std::wstring modStr = FormatFileTime(fad.ftLastWriteTime);
            std::wstring creStr = FormatFileTime(fad.ftCreationTime);
            ListView_SetItemText(hList, (int)i, 1, (LPWSTR)modStr.c_str());
            ListView_SetItemText(hList, (int)i, 2, (LPWSTR)creStr.c_str());
        }
    }

    wchar_t msg[128];
    swprintf_s(msg, L"Done: %d updated, %d failed.", success, failed);
    SetWindowTextW(hStatus, msg);
}

HWND MakeCtrl(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, HWND parent, int id) {
    HWND ctrl = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(ctrl, WM_SETFONT, (WPARAM)hFont, TRUE);
    return ctrl;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        hFont = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        hBrushDarkBg = CreateSolidBrush(DARK_BG);
        hBrushDarkEdit = CreateSolidBrush(DARK_EDIT);
        hBrushLightBg = GetSysColorBrush(COLOR_BTNFACE);

        MakeCtrl(L"BUTTON", L"Add files...", 0, 12, 10, 115, 28, hwnd, ID_BTN_ADD_FILES);
        MakeCtrl(L"BUTTON", L"Add folder...", 0, 133, 10, 115, 28, hwnd, ID_BTN_ADD_FOLDER);
        hChkRec = MakeCtrl(L"BUTTON", L"Include subfolders", BS_AUTOCHECKBOX, 256, 14, 145, 20, hwnd, ID_CHK_RECURSIVE);
        SendMessageW(hChkRec, BM_SETCHECK, BST_CHECKED, 0);

        MakeCtrl(L"BUTTON", L"Remove selected", 0, 488, 10, 125, 28, hwnd, ID_BTN_REMOVE);
        MakeCtrl(L"BUTTON", L"Clear list", 0, 619, 10, 88, 28, hwnd, ID_BTN_CLEAR);
        hBtnThemes = MakeCtrl(L"BUTTON", L"Themes", 0, 713, 10, 80, 28, hwnd, ID_BTN_THEMES);

        hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                                12, 46, 781, 330, hwnd, (HMENU)ID_LISTVIEW, NULL, NULL);
        ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        SendMessageW(hList, WM_SETFONT, (WPARAM)hFont, TRUE);

        LVCOLUMNW col = { 0 };
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.pszText = (LPWSTR)L"File";       col.cx = 475; col.fmt = LVCFMT_LEFT;   ListView_InsertColumn(hList, 0, &col);
        col.pszText = (LPWSTR)L"Modified";   col.cx = 145; col.fmt = LVCFMT_CENTER; ListView_InsertColumn(hList, 1, &col);
        col.pszText = (LPWSTR)L"Created";    col.cx = 145; col.fmt = LVCFMT_CENTER; ListView_InsertColumn(hList, 2, &col);

        MakeCtrl(L"BUTTON", L"New date and time", BS_GROUPBOX, 12, 386, 781, 86, hwnd, 0);

        MakeCtrl(L"STATIC", L"Day", 0, 26, 412, 30, 20, hwnd, 0);
        hEditDay = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER, 58, 409, 36, 24, hwnd, (HMENU)ID_EDIT_DAY, NULL, NULL);

        MakeCtrl(L"STATIC", L"Month", 0, 106, 412, 45, 20, hwnd, 0);
        hEditMonth = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER, 154, 409, 36, 24, hwnd, (HMENU)ID_EDIT_MONTH, NULL, NULL);

        MakeCtrl(L"STATIC", L"Year", 0, 202, 412, 30, 20, hwnd, 0);
        hEditYear = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER, 234, 409, 54, 24, hwnd, (HMENU)ID_EDIT_YEAR, NULL, NULL);

        MakeCtrl(L"STATIC", L"Hour", 0, 304, 412, 34, 20, hwnd, 0);
        hEditHour = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER, 340, 409, 36, 24, hwnd, (HMENU)ID_EDIT_HOUR, NULL, NULL);

        MakeCtrl(L"STATIC", L"Min", 0, 388, 412, 28, 20, hwnd, 0);
        hEditMin = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER, 418, 409, 36, 24, hwnd, (HMENU)ID_EDIT_MIN, NULL, NULL);

        MakeCtrl(L"STATIC", L"Sec", 0, 466, 412, 28, 20, hwnd, 0);
        hEditSec = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER, 496, 409, 36, 24, hwnd, (HMENU)ID_EDIT_SEC, NULL, NULL);

        for (HWND e : {hEditDay, hEditMonth, hEditYear, hEditHour, hEditMin, hEditSec})
            SendMessageW(e, WM_SETFONT, (WPARAM)hFont, TRUE);

        MakeCtrl(L"BUTTON", L"Now", 0, 548, 408, 52, 26, hwnd, ID_BTN_NOW);

        hChkMod = MakeCtrl(L"BUTTON", L"Date modified", BS_AUTOCHECKBOX, 26, 442, 120, 20, hwnd, ID_CHK_MOD);
        hChkAcc = MakeCtrl(L"BUTTON", L"Date accessed", BS_AUTOCHECKBOX, 155, 442, 120, 20, hwnd, ID_CHK_ACC);
        hChkCre = MakeCtrl(L"BUTTON", L"Date created", BS_AUTOCHECKBOX, 285, 442, 120, 20, hwnd, ID_CHK_CRE);
        SendMessageW(hChkMod, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(hChkAcc, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(hChkCre, BM_SETCHECK, BST_CHECKED, 0);

        hStatus = MakeCtrl(L"STATIC", L"Add files to begin.", 0, 12, 486, 550, 22, hwnd, ID_LBL_STATUS);
        MakeCtrl(L"BUTTON", L"Apply date", BS_DEFPUSHBUTTON, 653, 480, 140, 30, hwnd, ID_BTN_APPLY);

        SetNow();

        // Uncomment to start in dark mode:
        // ApplyTheme(hwnd, true);
        break;
    }
    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wParam;
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, g_darkMode ? hBrushDarkBg : hBrushLightBg);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        if (g_darkMode) {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, DARK_TEXT);
            SetBkColor(hdc, DARK_BG);
            return (INT_PTR)hBrushDarkBg;
        }
        break;
    }
    case WM_CTLCOLOREDIT: {
        if (g_darkMode) {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, DARK_TEXT);
            SetBkColor(hdc, DARK_EDIT);
            return (INT_PTR)hBrushDarkEdit;
        }
        break;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_BTN_ADD_FILES:  OnAddFiles(hwnd); break;
        case ID_BTN_ADD_FOLDER: OnAddFolder(hwnd); break;
        case ID_BTN_REMOVE:     OnRemoveSelected(); break;
        case ID_BTN_CLEAR:      OnClear(); break;
        case ID_BTN_THEMES:     OnThemesButton(hwnd); break;
        case ID_MENU_LIGHT:     ApplyTheme(hwnd, false); break;
        case ID_MENU_DARK:      ApplyTheme(hwnd, true); break;
        case ID_BTN_NOW:        SetNow(); break;
        case ID_BTN_APPLY:      OnApply(hwnd); break;
        }
        break;
    case WM_DESTROY:
        DeleteObject(hFont);
        DeleteObject(hBrushDarkBg);
        DeleteObject(hBrushDarkEdit);
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icex = { sizeof(icex), ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icex);

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"DateModifierClass";
    RegisterClassW(&wc);

    hMainWnd = CreateWindowExW(0, L"DateModifierClass", L"Date Modifier",
                               WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                               CW_USEDEFAULT, CW_USEDEFAULT, 820, 560,
                               NULL, NULL, hInst, NULL);
    ShowWindow(hMainWnd, nCmdShow);
    UpdateWindow(hMainWnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
