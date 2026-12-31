/*
 * clock-pato — Ultra-lightweight native Win32 C taskbar clock for Windows 11 (ARM64 & x64).
 * Cross-compiled from WSL using llvm-mingw (aarch64-w64-mingw32-clang / x86_64-w64-mingw32-clang).
 *
 * Features:
 *  - Custom 2-line taskbar clock with seconds & localized weekday (default: %#H:%M:%S / %a %#d. %#m. %Y)
 *  - Configurable multi-monitor placement (all / primary / secondary) + per-monitor DPI scaling
 *  - Dynamic taskbar background color sampling + automatic Windows 11 Light/Dark theme sync
 *  - Native ClearType rendering, hover highlight pill, rich tooltip
 *  - Auto-hide during fullscreen apps & taskbar auto-hide, auto-recovery after explorer.exe restart
 *  - Optional RAM (GlobalMemoryStatusEx) & Power/W (HWiNFO Shared Memory + native Battery fallback)
 *  - Native Settings dialog, tray icon, autostart toggle, ~2-4 MB RAM, ~0% CPU
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#define WINVER       0x0A00
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <uiautomation.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>
#include <powrprof.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <winhttp.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif

#ifndef APP_VERSION
#define APP_VERSION L"v0.1.0"
#endif

#define IDI_APPICON      1
#define MAX_CLOCKS       8
#define WM_TRAYICON      (WM_APP + 1)
#define WM_SHOW_SETTINGS (WM_APP + 2)
#define WM_UPDATE_RESULT (WM_APP + 3)
#define TIMER_TICK       1
#define TIMER_LAYOUT     2
#define TIMER_PREVIEW    3
#define TIMER_UPDATE     4

#define ID_MENU_SETTINGS 2001
#define ID_MENU_COPY     2002
#define ID_MENU_METRICS  2003
#define ID_MENU_RELOAD   2004
#define ID_MENU_EDIT_INI 2005
#define ID_MENU_REFRESH  2006
#define ID_MENU_UPDATE   2008
#define ID_MENU_HELP     2009
#define ID_MENU_EXIT     2007

#if defined(__aarch64__) || defined(_M_ARM64)
#define UPDATE_ASSET_NAME "clock-pato-arm64.exe"
#else
#define UPDATE_ASSET_NAME "clock-pato-x64.exe"
#endif

/* Settings dialog control IDs */
#define IDC_ED_LINE1     3001
#define IDC_ED_LINE2     3002
#define IDC_CB_MONITORS  3003
#define IDC_ED_FONTSIZE  3004
#define IDC_ED_PROFF     3005
#define IDC_ED_SECOFF    3006
#define IDC_ED_OFFX      3007
#define IDC_ED_OFFY      3008
#define IDC_CB_LCLICK    3009
#define IDC_CHK_FULLSCR  3010
#define IDC_CHK_TRAY     3011
#define IDC_CHK_AUTOST   3012
#define IDC_CHK_METRICS  3013
#define IDC_ED_MLINE1    3014
#define IDC_ED_MLINE2    3015
#define IDC_ED_HWINFO    3016
#define IDC_BTN_APPLY    3017
#define IDC_BTN_SAVE     3018
#define IDC_BTN_CLOSE    3019
#define IDC_LBL_STATUS   3020
#define IDC_CB_MPOS      3021
#define IDC_BTN_HELP     3022
#define IDC_BTN_DOCS     3023
#define IDC_CHK_AUTOCOLOR 3024

typedef enum {
    MON_ALL       = 0,
    MON_PRIMARY   = 1,
    MON_SECONDARY = 2
} MonitorMode;

typedef enum {
    CLICK_CALENDAR = 0,
    CLICK_COPY     = 1,
    CLICK_NONE     = 2
} LeftClickMode;

typedef enum {
    METRICS_POS_RIGHT = 0,
    METRICS_POS_LEFT  = 1
} MetricsPos;

typedef struct {
    wchar_t       line1[128];
    wchar_t       line2[128];
    MonitorMode   monitors;
    wchar_t       font_name[64];
    int           font_size;      /* 96-DPI logical em-px, default 12 */
    int           font_weight;    /* default 400 */
    int           primary_right_offset;
    int           secondary_right_offset;
    int           offset_x;
    int           offset_y;
    int           padding_x;
    int           min_width;
    LeftClickMode left_click;
    BOOL          tray_icon;
    BOOL          hide_fullscreen;
    BOOL          show_metrics;
    MetricsPos    metrics_pos;
    wchar_t       metrics_line1[128];
    wchar_t       metrics_line2[128];
    wchar_t       hwinfo_sensor[128];
    wchar_t       temp_sensor[64];
    BOOL          auto_color_metrics;
    int           temp_warn;
    int           temp_crit;
    int           power_warn;
    int           power_crit;
    int           ram_warn;
    int           ram_crit;
    int           rpm_warn;
    int           rpm_crit;
    BOOL          check_updates;
    wchar_t       github_token[128];
} Config;

#define MAX_HW_ENTRIES 16

typedef struct {
    wchar_t label[64];
    wchar_t value[64];
    double  raw;
    BOOL    has_raw;
} HwEntry;

typedef struct {
    double  ram_used_gb;
    double  ram_free_gb;
    double  ram_total_gb;
    DWORD   ram_pct;
    BOOL    has_power;
    double  power_w;
    BOOL    power_from_hwinfo;
    wchar_t power_source[64];
    BOOL    has_cpu_temp;
    double  cpu_temp_c;
    wchar_t temp_source[64];
    BOOL    has_fan;
    double  fan_rpm;
    HwEntry hw_entries[MAX_HW_ENTRIES];
    int     hw_count;
    BOOL    ac_online;
    BOOL    charging;
    BOOL    discharging;
    int     bat_pct;
} SysMetrics;

#define MAX_LEFT_UIA_RECTS 16

typedef struct {
    HWND     hwnd;
    HWND     hwnd_tip;
    HWND     hwnd_metrics;
    HWND     hwnd_metrics_tip;
    HWND     tray_hwnd;
    HMONITOR hmon;
    BOOL     is_primary;
    UINT     dpi;
    RECT     rect;
    RECT     metrics_rect;
    RECT     native_rect;
    BOOL     has_native_rect;
    int      left_limit;
    BOOL     has_left_limit;
    int      right_limit;
    BOOL     has_right_limit;
    RECT     left_uia_rects[MAX_LEFT_UIA_RECTS];
    int      left_uia_count;
    ULONGLONG last_uia_ms;
    COLORREF bg_color;
    BOOL     bg_valid;
    COLORREF metrics_bg;
    BOOL     metrics_bg_valid;
    BOOL     hovered;
    BOOL     metrics_hovered;
    BOOL     hidden;
    BOOL     metrics_hidden;
    HFONT    hfont;
    HFONT    hfont_metrics;
    HFONT    hfont_metrics_bold;
    wchar_t  cur_l1[128];
    wchar_t  cur_l2[128];
    wchar_t  cur_m1[256];
    wchar_t  cur_m2[256];
    wchar_t  tip_text[512];
} ClockInstance;

/* HWiNFO Shared Memory v2 binary structures */
#pragma pack(push, 1)
typedef struct {
    DWORD dwSignature;
    DWORD dwVersion;
    DWORD dwRevision;
    INT64 poll_time;
    DWORD dwOffsetOfSensorSection;
    DWORD dwSizeOfSensorElement;
    DWORD dwNumSensorElements;
    DWORD dwOffsetOfReadingSection;
    DWORD dwSizeOfReadingElement;
    DWORD dwNumReadingElements;
} HwinfoHeader;

typedef struct {
    DWORD  tReading;
    DWORD  dwSensorIndex;
    DWORD  dwReadingID;
    char   szLabelOrig[128];
    char   szLabelUser[128];
    char   szUnit[16];
    double Value;
    double ValueMin;
    double ValueMax;
    double ValueAvg;
} HwinfoReading;
#pragma pack(pop)

static HINSTANCE      g_hinst = NULL;
static IUIAutomation *g_uia = NULL;
static HWND           g_host_hwnd = NULL;
static HWND           g_settings_hwnd = NULL;
static HICON          g_app_icon = NULL;
static UINT           g_msg_taskbar_created = 0;
static BOOL           g_tray_added = FALSE;
static BOOL           g_light_theme = TRUE;
static wchar_t        g_ini_path[MAX_PATH] = {0};
static Config         g_cfg;
static SysMetrics     g_metrics;
static ClockInstance  g_clocks[MAX_CLOCKS];
static int            g_clock_count = 0;
static ULONGLONG      g_last_bg_sample = 0;
static ULONGLONG      g_last_metrics_ms = 0;

/* Forward declarations */
static void rebuild_clocks(void);
static void update_all_clocks(BOOL force_layout);
static void open_settings_dialog(void);
static void sync_tray_icon(void);
static void start_update_check(BOOL manual);

/* -------------------------------------------------------------------------
 * Utility helpers
 * ------------------------------------------------------------------------- */

static int dpi_scale(int val, UINT dpi) {
    return MulDiv(val, (int)(dpi ? dpi : 96), 96);
}

static BOOL is_light_taskbar_theme(void) {
    DWORD val = 1, sz = sizeof(val);
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hk) == ERROR_SUCCESS) {
        RegQueryValueExW(hk, L"SystemUsesLightTheme", NULL, NULL, (LPBYTE)&val, &sz);
        RegCloseKey(hk);
    }
    return val != 0;
}

static BOOL is_light_app_theme(void) {
    DWORD val = 1, sz = sizeof(val);
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hk) == ERROR_SUCCESS) {
        RegQueryValueExW(hk, L"AppsUseLightTheme", NULL, NULL, (LPBYTE)&val, &sz);
        RegCloseKey(hk);
    }
    return val != 0;
}

static BOOL get_startup_shortcut_path(wchar_t *out, size_t cap) {
    wchar_t dir[MAX_PATH] = {0};
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_STARTUP, NULL, 0, dir)) || !dir[0]) {
        return FALSE;
    }
    swprintf(out, cap, L"%s\\clock-pato.lnk", dir);
    return TRUE;
}

static BOOL get_autostart_enabled(void) {
    wchar_t lnk[MAX_PATH] = {0};
    if (!get_startup_shortcut_path(lnk, MAX_PATH)) return FALSE;
    DWORD attr = GetFileAttributesW(lnk);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

static void set_autostart_enabled(BOOL enable) {
    wchar_t lnk[MAX_PATH] = {0};
    if (!get_startup_shortcut_path(lnk, MAX_PATH)) return;

    if (!enable) {
        DeleteFileW(lnk);
        return;
    }

    wchar_t exe[MAX_PATH] = {0};
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH) || !exe[0]) return;
    wchar_t workdir[MAX_PATH] = {0};
    wcsncpy(workdir, exe, MAX_PATH - 1);
    wchar_t *slash = wcsrchr(workdir, L'\\');
    if (slash) *slash = L'\0';

    IShellLinkW *psl = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
            &IID_IShellLinkW, (void **)&psl)) && psl) {
        IShellLinkW_SetPath(psl, exe);
        if (workdir[0]) IShellLinkW_SetWorkingDirectory(psl, workdir);
        IShellLinkW_SetDescription(psl, L"clock-pato taskbar clock");

        IPersistFile *ppf = NULL;
        if (SUCCEEDED(IShellLinkW_QueryInterface(psl, &IID_IPersistFile, (void **)&ppf)) && ppf) {
            IPersistFile_Save(ppf, lnk, TRUE);
            IPersistFile_Release(ppf);
        }
        IShellLinkW_Release(psl);
    }
}

static void copy_text_to_clipboard(const wchar_t *text) {
    if (!text || !text[0]) return;
    if (!OpenClipboard(g_host_hwnd)) return;
    EmptyClipboard();
    size_t len = wcslen(text) + 1;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, len * sizeof(wchar_t));
    if (hg) {
        wchar_t *dst = (wchar_t *)GlobalLock(hg);
        if (dst) {
            memcpy(dst, text, len * sizeof(wchar_t));
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
}

static void trigger_windows_calendar(void) {
    INPUT in[4];
    ZeroMemory(in, sizeof(in));
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_LWIN;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = 'N';
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = 'N';     in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_LWIN; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

/* -------------------------------------------------------------------------
 * Configuration (INI)
 * ------------------------------------------------------------------------- */

static void set_default_config(Config *c) {
    ZeroMemory(c, sizeof(*c));
    wcsncpy(c->line1, L"%#H:%M:%S", 127);
    wcsncpy(c->line2, L"%a %#d. %#m. %Y", 127);
    c->monitors = MON_ALL;
    wcsncpy(c->font_name, L"Segoe UI", 63);
    c->font_size = 12;
    c->font_weight = 400;
    c->primary_right_offset = -1;
    c->secondary_right_offset = -1;
    c->offset_x = 0;
    c->offset_y = 0;
    c->padding_x = 4;
    c->min_width = 76;
    c->left_click = CLICK_CALENDAR;
    c->tray_icon = TRUE;
    c->hide_fullscreen = TRUE;
    c->show_metrics = FALSE;
    c->metrics_pos = METRICS_POS_RIGHT;
    wcsncpy(c->metrics_line1, L"{ram_used}/{ram_total}G", 127);
    wcsncpy(c->metrics_line2, L"{power}", 127);
    c->hwinfo_sensor[0] = L'\0';
    c->temp_sensor[0] = L'\0';
    c->auto_color_metrics = FALSE;
    c->temp_warn = 65;
    c->temp_crit = 80;
    c->power_warn = 25;
    c->power_crit = 40;
    c->ram_warn = 75;
    c->ram_crit = 90;
    c->rpm_warn = 2800;
    c->rpm_crit = 4000;
    c->check_updates = TRUE;
    c->github_token[0] = L'\0';
}

static void init_ini_path(void) {
    wchar_t exe[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wchar_t *slash = wcsrchr(exe, L'\\');
    if (slash) *(slash + 1) = L'\0';
    swprintf(g_ini_path, MAX_PATH, L"%sclock-pato.ini", exe);
}

static void save_config(void) {
    const wchar_t *mon_str = (g_cfg.monitors == MON_PRIMARY) ? L"primary" :
                             (g_cfg.monitors == MON_SECONDARY) ? L"secondary" : L"all";
    const wchar_t *clk_str = (g_cfg.left_click == CLICK_COPY) ? L"copy" :
                             (g_cfg.left_click == CLICK_NONE) ? L"none" : L"calendar";
    wchar_t buf[64];

    WritePrivateProfileStringW(L"General", L"line1", g_cfg.line1, g_ini_path);
    WritePrivateProfileStringW(L"General", L"line2", g_cfg.line2, g_ini_path);
    WritePrivateProfileStringW(L"General", L"monitors", mon_str, g_ini_path);
    WritePrivateProfileStringW(L"General", L"font_name", g_cfg.font_name, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.font_size);
    WritePrivateProfileStringW(L"General", L"font_size", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.font_weight);
    WritePrivateProfileStringW(L"General", L"font_weight", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.primary_right_offset);
    WritePrivateProfileStringW(L"General", L"primary_right_offset", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.secondary_right_offset);
    WritePrivateProfileStringW(L"General", L"secondary_right_offset", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.offset_x);
    WritePrivateProfileStringW(L"General", L"offset_x", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.offset_y);
    WritePrivateProfileStringW(L"General", L"offset_y", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.padding_x);
    WritePrivateProfileStringW(L"General", L"padding_x", buf, g_ini_path);
    swprintf(buf, 64, L"%d", g_cfg.min_width);
    WritePrivateProfileStringW(L"General", L"min_width", buf, g_ini_path);
    WritePrivateProfileStringW(L"General", L"left_click", clk_str, g_ini_path);
    WritePrivateProfileStringW(L"General", L"tray_icon", g_cfg.tray_icon ? L"1" : L"0", g_ini_path);
    WritePrivateProfileStringW(L"General", L"hide_fullscreen", g_cfg.hide_fullscreen ? L"1" : L"0", g_ini_path);
    WritePrivateProfileStringW(L"General", L"show_metrics", g_cfg.show_metrics ? L"1" : L"0", g_ini_path);
    WritePrivateProfileStringW(L"General", L"metrics_position",
        (g_cfg.metrics_pos == METRICS_POS_LEFT) ? L"left" : L"right", g_ini_path);
    WritePrivateProfileStringW(L"General", L"metrics_line1", g_cfg.metrics_line1, g_ini_path);
    WritePrivateProfileStringW(L"General", L"metrics_line2", g_cfg.metrics_line2, g_ini_path);
    WritePrivateProfileStringW(L"General", L"hwinfo_sensor", g_cfg.hwinfo_sensor, g_ini_path);
    if (g_cfg.temp_sensor[0]) {
        WritePrivateProfileStringW(L"General", L"temp_sensor", g_cfg.temp_sensor, g_ini_path);
    }
    WritePrivateProfileStringW(L"General", L"auto_color_metrics", g_cfg.auto_color_metrics ? L"1" : L"0", g_ini_path);
    WritePrivateProfileStringW(L"General", L"check_updates", g_cfg.check_updates ? L"1" : L"0", g_ini_path);
    if (g_cfg.github_token[0]) {
        WritePrivateProfileStringW(L"General", L"github_token", g_cfg.github_token, g_ini_path);
    }
}

static void load_config(void) {
    set_default_config(&g_cfg);
    if (GetFileAttributesW(g_ini_path) == INVALID_FILE_ATTRIBUTES) {
        save_config();
        return;
    }
    wchar_t tmp[128] = {0};
    GetPrivateProfileStringW(L"General", L"line1", g_cfg.line1, g_cfg.line1, 128, g_ini_path);
    GetPrivateProfileStringW(L"General", L"line2", g_cfg.line2, g_cfg.line2, 128, g_ini_path);

    GetPrivateProfileStringW(L"General", L"monitors", L"all", tmp, 128, g_ini_path);
    if (_wcsicmp(tmp, L"primary") == 0) g_cfg.monitors = MON_PRIMARY;
    else if (_wcsicmp(tmp, L"secondary") == 0) g_cfg.monitors = MON_SECONDARY;
    else g_cfg.monitors = MON_ALL;

    GetPrivateProfileStringW(L"General", L"font_name", g_cfg.font_name, g_cfg.font_name, 64, g_ini_path);
    g_cfg.font_size = (int)GetPrivateProfileIntW(L"General", L"font_size", g_cfg.font_size, g_ini_path);
    if (g_cfg.font_size < 8) g_cfg.font_size = 8;
    if (g_cfg.font_size > 28) g_cfg.font_size = 28;
    g_cfg.font_weight = (int)GetPrivateProfileIntW(L"General", L"font_weight", g_cfg.font_weight, g_ini_path);
    g_cfg.primary_right_offset = (int)GetPrivateProfileIntW(L"General", L"primary_right_offset", g_cfg.primary_right_offset, g_ini_path);
    g_cfg.secondary_right_offset = (int)GetPrivateProfileIntW(L"General", L"secondary_right_offset", g_cfg.secondary_right_offset, g_ini_path);
    g_cfg.offset_x = (int)GetPrivateProfileIntW(L"General", L"offset_x", g_cfg.offset_x, g_ini_path);
    g_cfg.offset_y = (int)GetPrivateProfileIntW(L"General", L"offset_y", g_cfg.offset_y, g_ini_path);
    g_cfg.padding_x = (int)GetPrivateProfileIntW(L"General", L"padding_x", g_cfg.padding_x, g_ini_path);
    if (g_cfg.padding_x < 2) g_cfg.padding_x = 2;
    g_cfg.min_width = (int)GetPrivateProfileIntW(L"General", L"min_width", g_cfg.min_width, g_ini_path);
    if (g_cfg.min_width < 40) g_cfg.min_width = 40;

    GetPrivateProfileStringW(L"General", L"left_click", L"calendar", tmp, 128, g_ini_path);
    if (_wcsicmp(tmp, L"copy") == 0) g_cfg.left_click = CLICK_COPY;
    else if (_wcsicmp(tmp, L"none") == 0) g_cfg.left_click = CLICK_NONE;
    else g_cfg.left_click = CLICK_CALENDAR;

    g_cfg.tray_icon = GetPrivateProfileIntW(L"General", L"tray_icon", 1, g_ini_path) != 0;
    g_cfg.hide_fullscreen = GetPrivateProfileIntW(L"General", L"hide_fullscreen", 1, g_ini_path) != 0;
    g_cfg.show_metrics = GetPrivateProfileIntW(L"General", L"show_metrics", 0, g_ini_path) != 0;
    GetPrivateProfileStringW(L"General", L"metrics_position", L"right", tmp, 128, g_ini_path);
    if (_wcsicmp(tmp, L"left") == 0 || wcscmp(tmp, L"1") == 0) g_cfg.metrics_pos = METRICS_POS_LEFT;
    else g_cfg.metrics_pos = METRICS_POS_RIGHT;
    GetPrivateProfileStringW(L"General", L"metrics_line1", g_cfg.metrics_line1, g_cfg.metrics_line1, 128, g_ini_path);
    GetPrivateProfileStringW(L"General", L"metrics_line2", g_cfg.metrics_line2, g_cfg.metrics_line2, 128, g_ini_path);
    GetPrivateProfileStringW(L"General", L"hwinfo_sensor", L"", g_cfg.hwinfo_sensor, 128, g_ini_path);
    GetPrivateProfileStringW(L"General", L"temp_sensor", L"", g_cfg.temp_sensor, 64, g_ini_path);
    g_cfg.auto_color_metrics = GetPrivateProfileIntW(L"General", L"auto_color_metrics", 0, g_ini_path) != 0;
    g_cfg.temp_warn  = (int)GetPrivateProfileIntW(L"General", L"temp_warn",  g_cfg.temp_warn,  g_ini_path);
    g_cfg.temp_crit  = (int)GetPrivateProfileIntW(L"General", L"temp_crit",  g_cfg.temp_crit,  g_ini_path);
    g_cfg.power_warn = (int)GetPrivateProfileIntW(L"General", L"power_warn", g_cfg.power_warn, g_ini_path);
    g_cfg.power_crit = (int)GetPrivateProfileIntW(L"General", L"power_crit", g_cfg.power_crit, g_ini_path);
    g_cfg.ram_warn   = (int)GetPrivateProfileIntW(L"General", L"ram_warn",   g_cfg.ram_warn,   g_ini_path);
    g_cfg.ram_crit   = (int)GetPrivateProfileIntW(L"General", L"ram_crit",   g_cfg.ram_crit,   g_ini_path);
    g_cfg.rpm_warn   = (int)GetPrivateProfileIntW(L"General", L"rpm_warn",   g_cfg.rpm_warn,   g_ini_path);
    g_cfg.rpm_crit   = (int)GetPrivateProfileIntW(L"General", L"rpm_crit",   g_cfg.rpm_crit,   g_ini_path);
    g_cfg.check_updates = GetPrivateProfileIntW(L"General", L"check_updates", 1, g_ini_path) != 0;
    GetPrivateProfileStringW(L"General", L"github_token", L"", g_cfg.github_token, 128, g_ini_path);
}

/* -------------------------------------------------------------------------
 * System Metrics: RAM + HWiNFO Shared Memory + Native Battery Power
 * ------------------------------------------------------------------------- */

static BOOL ci_contains_ascii(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return FALSE;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return TRUE;
    }
    return FALSE;
}

static BOOL read_hwinfo_power(double *out_watts, wchar_t *out_label, size_t label_cap) {
    HANDLE hMap = OpenFileMappingW(FILE_MAP_READ, FALSE, L"Global\\HWiNFO_SENS_SM2");
    if (!hMap) return FALSE;

    const BYTE *base = (const BYTE *)MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (!base) {
        CloseHandle(hMap);
        return FALSE;
    }

    BOOL found = FALSE;
    const HwinfoHeader *hdr = (const HwinfoHeader *)base;
    /* Signature "HWiS" = 0x53695748 */
    if (hdr->dwSignature == 0x53695748 &&
        hdr->dwNumReadingElements > 0 &&
        hdr->dwNumReadingElements < 16384 &&
        hdr->dwSizeOfReadingElement >= sizeof(HwinfoReading)) {

        char custom_needle[128] = {0};
        if (g_cfg.hwinfo_sensor[0]) {
            WideCharToMultiByte(CP_UTF8, 0, g_cfg.hwinfo_sensor, -1, custom_needle, sizeof(custom_needle) - 1, NULL, NULL);
        }

        static const char *auto_names[] = {
            "Total System Power",
            "System",
            "Charge Rate",
            "Discharge Rate",
            "Battery Power",
            "CPU Package Power",
            "Package Power",
            "SoC Power",
            "Power"
        };
        int best_prio = 999;
        double best_val = 0.0;
        char best_lbl[128] = {0};

        for (DWORD i = 0; i < hdr->dwNumReadingElements; i++) {
            const HwinfoReading *rd = (const HwinfoReading *)(
                base + hdr->dwOffsetOfReadingSection + (size_t)i * hdr->dwSizeOfReadingElement);

            BOOL is_watt = (rd->tReading == 5) ||
                           (strcmp(rd->szUnit, "W") == 0) ||
                           (strcmp(rd->szUnit, "mW") == 0);
            if (!is_watt) continue;

            const char *lbl = rd->szLabelUser[0] ? rd->szLabelUser : rd->szLabelOrig;
            double val_w = (strcmp(rd->szUnit, "mW") == 0) ? (rd->Value / 1000.0) : rd->Value;

            if (custom_needle[0]) {
                BOOL exact = (_stricmp(rd->szLabelUser, custom_needle) == 0) ||
                             (_stricmp(rd->szLabelOrig, custom_needle) == 0);
                BOOL sub   = ci_contains_ascii(rd->szLabelUser, custom_needle) ||
                             ci_contains_ascii(rd->szLabelOrig, custom_needle);
                if (exact) {
                    best_val = val_w;
                    strncpy(best_lbl, lbl, sizeof(best_lbl) - 1);
                    best_prio = 0;
                    break;
                } else if (sub && best_prio > 1) {
                    best_val = val_w;
                    strncpy(best_lbl, lbl, sizeof(best_lbl) - 1);
                    best_prio = 1;
                }
            } else {
                for (int p = 0; p < (int)(sizeof(auto_names) / sizeof(auto_names[0])); p++) {
                    if (p < best_prio && ci_contains_ascii(lbl, auto_names[p])) {
                        best_prio = p;
                        best_val = val_w;
                        strncpy(best_lbl, lbl, sizeof(best_lbl) - 1);
                        break;
                    }
                }
            }
        }

        if (best_prio < 999) {
            *out_watts = best_val;
            MultiByteToWideChar(CP_UTF8, 0, best_lbl, -1, out_label, (int)label_cap);
            found = TRUE;
        }
    }

    UnmapViewOfFile(base);
    CloseHandle(hMap);
    return found;
}

static BOOL ci_contains_wide(const wchar_t *hay, const wchar_t *needle) {
    if (!hay || !needle || !needle[0]) return FALSE;
    size_t nlen = wcslen(needle);
    for (const wchar_t *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] && towlower(p[i]) == towlower(needle[i])) i++;
        if (i == nlen) return TRUE;
    }
    return FALSE;
}

static BOOL parse_double_wide(const wchar_t *s, double *out_val) {
    if (!s || !s[0]) return FALSE;
    wchar_t buf[64] = {0};
    size_t bi = 0;
    BOOL started = FALSE;
    for (const wchar_t *p = s; *p && bi < 62; p++) {
        if ((*p >= L'0' && *p <= L'9') || (!started && (*p == L'-' || *p == L'+'))) {
            buf[bi++] = *p;
            started = TRUE;
        } else if (started && (*p == L'.' || *p == L',')) {
            buf[bi++] = L'.';
        } else if (started) {
            break;
        }
    }
    if (!started) return FALSE;
    buf[bi] = L'\0';
    wchar_t *endp = NULL;
    double v = wcstod(buf, &endp);
    if (endp == buf) return FALSE;
    *out_val = v;
    return TRUE;
}

static BOOL read_hwinfo_gadget_power(double *out_watts, wchar_t *out_label, size_t label_cap) {
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\HWiNFO64\\VSB", 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return FALSE;
    }

    BOOL found = FALSE;
    int best_prio = 999;
    double best_val = 0.0;
    wchar_t best_lbl[64] = {0};

    for (int i = 0; i < 32; i++) {
        wchar_t k_lbl[32], k_val[32], k_raw[32];
        swprintf(k_lbl, 32, L"Label%d", i);
        swprintf(k_val, 32, L"Value%d", i);
        swprintf(k_raw, 32, L"ValueRaw%d", i);

        wchar_t lbl[128] = {0}, val_s[128] = {0}, raw_s[128] = {0};
        DWORD sz = sizeof(lbl);
        if (RegQueryValueExW(hk, k_lbl, NULL, NULL, (LPBYTE)lbl, &sz) != ERROR_SUCCESS) {
            continue;
        }
        sz = sizeof(val_s);
        RegQueryValueExW(hk, k_val, NULL, NULL, (LPBYTE)val_s, &sz);
        sz = sizeof(raw_s);
        RegQueryValueExW(hk, k_raw, NULL, NULL, (LPBYTE)raw_s, &sz);

        BOOL is_mw = (wcsstr(val_s, L"mW") != NULL);
        BOOL is_w  = is_mw || (wcsstr(val_s, L" W") != NULL) ||
                     (wcslen(val_s) > 0 && val_s[wcslen(val_s) - 1] == L'W');

        int prio = 999;
        if (g_cfg.hwinfo_sensor[0]) {
            if (_wcsicmp(lbl, g_cfg.hwinfo_sensor) == 0) prio = 0;
            else if (ci_contains_wide(lbl, g_cfg.hwinfo_sensor)) prio = 1;
        } else if (is_w) {
            prio = 2;
        }
        if (prio >= best_prio) continue;
        if (!is_w && !g_cfg.hwinfo_sensor[0]) continue;

        double v = 0.0;
        if (!parse_double_wide(raw_s[0] ? raw_s : val_s, &v)) continue;
        if (is_mw) v /= 1000.0;

        best_prio = prio;
        best_val = v;
        wcsncpy(best_lbl, lbl, 63);
        found = TRUE;
        if (best_prio == 0) break;
    }

    RegCloseKey(hk);
    if (found) {
        *out_watts = best_val;
        wcsncpy(out_label, best_lbl, label_cap - 1);
        out_label[label_cap - 1] = L'\0';
    }
    return found;
}

static void load_hwinfo_gadget_entries(void) {
    g_metrics.hw_count = 0;
    g_metrics.has_cpu_temp = FALSE;
    g_metrics.temp_source[0] = L'\0';
    g_metrics.has_fan = FALSE;

    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\HWiNFO64\\VSB", 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return;
    }

    for (int i = 0; i < 32 && g_metrics.hw_count < MAX_HW_ENTRIES; i++) {
        wchar_t k_lbl[32], k_val[32], k_raw[32];
        swprintf(k_lbl, 32, L"Label%d", i);
        swprintf(k_val, 32, L"Value%d", i);
        swprintf(k_raw, 32, L"ValueRaw%d", i);

        wchar_t lbl[128] = {0}, val_s[128] = {0}, raw_s[128] = {0};
        DWORD sz = sizeof(lbl);
        if (RegQueryValueExW(hk, k_lbl, NULL, NULL, (LPBYTE)lbl, &sz) != ERROR_SUCCESS || !lbl[0]) {
            continue;
        }
        sz = sizeof(val_s);
        RegQueryValueExW(hk, k_val, NULL, NULL, (LPBYTE)val_s, &sz);
        sz = sizeof(raw_s);
        RegQueryValueExW(hk, k_raw, NULL, NULL, (LPBYTE)raw_s, &sz);

        HwEntry *e = &g_metrics.hw_entries[g_metrics.hw_count++];
        wcsncpy(e->label, lbl, 63); e->label[63] = L'\0';
        wcsncpy(e->value, val_s, 63); e->value[63] = L'\0';
        e->has_raw = parse_double_wide(raw_s[0] ? raw_s : val_s, &e->raw);

        if (e->has_raw) {
            BOOL is_temp = (wcsstr(val_s, L"\x00B0" L"C") != NULL) || (wcsstr(val_s, L" C") != NULL);
            BOOL is_rpm  = (wcsstr(val_s, L"RPM") != NULL) || ci_contains_wide(lbl, L"fan");
            if (is_temp && !g_metrics.has_cpu_temp) {
                BOOL match = FALSE;
                if (g_cfg.temp_sensor[0]) {
                    match = ci_contains_wide(lbl, g_cfg.temp_sensor);
                } else {
                    match = ci_contains_wide(lbl, L"cpu") || ci_contains_wide(lbl, L"soc") ||
                            ci_contains_wide(lbl, L"package") || ci_contains_wide(lbl, L"core") ||
                            ci_contains_wide(lbl, L"temp");
                }
                if (match) {
                    g_metrics.has_cpu_temp = TRUE;
                    g_metrics.cpu_temp_c = e->raw;
                    swprintf(g_metrics.temp_source, 64, L"HWiNFO: %s", lbl);
                }
            }
            if (is_rpm && !g_metrics.has_fan) {
                g_metrics.has_fan = TRUE;
                g_metrics.fan_rpm = e->raw;
            }
        }
    }
    RegCloseKey(hk);
}

static BOOL lookup_hwinfo_gadget_entry(const wchar_t *query, wchar_t *out, size_t cap) {
    if (!query || !query[0] || g_metrics.hw_count == 0) return FALSE;
    const HwEntry *best = NULL;
    for (int i = 0; i < g_metrics.hw_count; i++) {
        if (_wcsicmp(g_metrics.hw_entries[i].label, query) == 0) {
            best = &g_metrics.hw_entries[i];
            break;
        }
        if (!best && ci_contains_wide(g_metrics.hw_entries[i].label, query)) {
            best = &g_metrics.hw_entries[i];
        }
    }
    if (!best) return FALSE;

    if (best->has_raw) {
        if (wcsstr(best->value, L"mW") != NULL) {
            swprintf(out, cap, L"%.1f W", best->raw / 1000.0);
            return TRUE;
        }
        if (wcsstr(best->value, L" W") != NULL) {
            swprintf(out, cap, L"%.1f W", best->raw);
            return TRUE;
        }
        if (wcsstr(best->value, L"\x00B0" L"C") != NULL) {
            swprintf(out, cap, L"%.0f \x00B0" L"C", best->raw);
            return TRUE;
        }
        if (wcsstr(best->value, L"RPM") != NULL) {
            swprintf(out, cap, L"%.0f RPM", best->raw);
            return TRUE;
        }
    }
    wcsncpy(out, best->value, cap - 1);
    out[cap - 1] = L'\0';
    return TRUE;
}

static BOOL read_asus_fan_rpm(double *out_rpm) {
    HANDLE h = CreateFileW(L"\\\\.\\ATKACPI", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;

    DWORD in_buf[3] = { 0x53545344U, 4U, 0x00110013U }; /* "DSTS", len=4, CPU_FAN */
    DWORD out_buf[4] = {0};
    DWORD ret = 0;
    BOOL ok = DeviceIoControl(h, 0x0022240CU, in_buf, sizeof(in_buf),
        out_buf, sizeof(out_buf), &ret, NULL);
    CloseHandle(h);

    if (!ok || ret < 4) return FALSE;
    DWORD raw = out_buf[0];
    if ((raw & 0x00010000U) == 0) return FALSE; /* Sensor not present */
    DWORD val = raw & 0xFFFFU;
    /* ASUS ATKACPI returns speed in hundreds of RPM (e.g. 23 -> 2300 RPM) */
    if (val > 0 && val < 150) val *= 100;
    *out_rpm = (double)val;
    return TRUE;
}

static PDH_HQUERY   g_pdh_query = NULL;
static PDH_HCOUNTER g_pdh_temp_ctr = NULL;

static BOOL is_primary_cpu_thermal_zone(const wchar_t *name) {
    if (!name || !name[0]) return FALSE;
    if (ci_contains_wide(name, L"cpu") || ci_contains_wide(name, L"pkg") ||
        ci_contains_wide(name, L"thm0") || ci_contains_wide(name, L"tz00") ||
        ci_contains_wide(name, L"tz01") || ci_contains_wide(name, L"tz99")) {
        return TRUE;
    }
    /* Match low-numbered ACPI zones like \_sb.tz0 .. \_sb.tz6 (CPU/SoC cores on Snapdragon X & laptops) */
    const wchar_t *p = wcsstr(name, L"tz");
    if (!p) p = wcsstr(name, L"TZ");
    if (p && p[2] >= L'0' && p[2] <= L'6' && (p[3] == L'\0' || p[3] < L'0' || p[3] > L'9')) {
        return TRUE;
    }
    return FALSE;
}

static BOOL read_thermal_zone_temp_c(double *out_c, wchar_t *out_src, size_t src_cap) {
    if (!g_pdh_query) {
        if (PdhOpenQueryW(NULL, 0, &g_pdh_query) != ERROR_SUCCESS) {
            g_pdh_query = NULL;
            return FALSE;
        }
        if (PdhAddEnglishCounterW(g_pdh_query,
                L"\\Thermal Zone Information(*)\\Temperature", 0, &g_pdh_temp_ctr) != ERROR_SUCCESS) {
            PdhCloseQuery(g_pdh_query);
            g_pdh_query = NULL;
            g_pdh_temp_ctr = NULL;
            return FALSE;
        }
    }
    if (PdhCollectQueryData(g_pdh_query) != ERROR_SUCCESS) return FALSE;

    DWORD buf_sz = 0, item_cnt = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(g_pdh_temp_ctr, PDH_FMT_DOUBLE, &buf_sz, &item_cnt, NULL);
    if (st != (PDH_STATUS)PDH_MORE_DATA || buf_sz == 0 || item_cnt == 0) return FALSE;

    PDH_FMT_COUNTERVALUE_ITEM_W *items = (PDH_FMT_COUNTERVALUE_ITEM_W *)malloc(buf_sz);
    if (!items) return FALSE;

    typedef struct { double c; wchar_t name[64]; BOOL primary; } TzSample;
    TzSample samples[64];
    int scnt = 0;
    BOOL found = FALSE;
    double best_c = 0.0;
    wchar_t best_name[64] = {0};

    if (PdhGetFormattedCounterArrayW(g_pdh_temp_ctr, PDH_FMT_DOUBLE, &buf_sz, &item_cnt, items) == ERROR_SUCCESS) {
        for (DWORD i = 0; i < item_cnt && scnt < 64; i++) {
            if (items[i].FmtValue.CStatus == ERROR_SUCCESS) {
                double c = items[i].FmtValue.doubleValue - 273.15;
                if (c >= 15.0 && c <= 115.0) {
                    const wchar_t *nm = items[i].szName ? items[i].szName : L"";
                    if (g_cfg.temp_sensor[0] && ci_contains_wide(nm, g_cfg.temp_sensor)) {
                        best_c = c;
                        wcsncpy(best_name, nm, 63);
                        found = TRUE;
                        break;
                    }
                    samples[scnt].c = c;
                    wcsncpy(samples[scnt].name, nm, 63);
                    samples[scnt].name[63] = L'\0';
                    samples[scnt].primary = is_primary_cpu_thermal_zone(nm);
                    scnt++;
                }
            }
        }
    }
    free(items);

    if (!found && scnt > 0) {
        /* Compute median across all valid zones to reject single peripheral/PMIC outliers (e.g. tz37 at 90C) */
        double sorted[64];
        for (int i = 0; i < scnt; i++) sorted[i] = samples[i].c;
        for (int i = 1; i < scnt; i++) {
            double k = sorted[i];
            int j = i - 1;
            while (j >= 0 && sorted[j] > k) { sorted[j + 1] = sorted[j]; j--; }
            sorted[j + 1] = k;
        }
        double median_c = sorted[scnt / 2];
        double outlier_cap = (scnt >= 4) ? (median_c + 20.0) : 115.0;

        /* Prefer primary CPU thermal zones (tz0..tz6, tz99, thm0, cpu) if any are present */
        BOOL has_primary = FALSE;
        for (int i = 0; i < scnt; i++) {
            if (samples[i].primary && samples[i].c <= outlier_cap) {
                if (!has_primary || samples[i].c > best_c) {
                    best_c = samples[i].c;
                    wcsncpy(best_name, samples[i].name, 63);
                    has_primary = TRUE;
                }
            }
        }
        if (has_primary) {
            found = TRUE;
        } else {
            for (int i = 0; i < scnt; i++) {
                if (samples[i].c <= outlier_cap) {
                    if (!found || samples[i].c > best_c) {
                        best_c = samples[i].c;
                        wcsncpy(best_name, samples[i].name, 63);
                        found = TRUE;
                    }
                }
            }
        }
    }

    if (found) {
        *out_c = best_c;
        if (out_src && src_cap > 0) {
            wcsncpy(out_src, best_name, src_cap - 1);
            out_src[src_cap - 1] = L'\0';
        }
    }
    return found;
}

static void refresh_sys_metrics(void) {
    ULONGLONG now = GetTickCount64();
    if (g_last_metrics_ms && (now - g_last_metrics_ms) < 1800) return;
    g_last_metrics_ms = now;

    load_hwinfo_gadget_entries();

    if (!g_metrics.has_fan) {
        double rpm = 0.0;
        if (read_asus_fan_rpm(&rpm)) {
            g_metrics.has_fan = TRUE;
            g_metrics.fan_rpm = rpm;
        }
    }
    if (!g_metrics.has_cpu_temp) {
        double tc = 0.0;
        wchar_t tsrc[64] = {0};
        if (read_thermal_zone_temp_c(&tc, tsrc, 64)) {
            g_metrics.has_cpu_temp = TRUE;
            g_metrics.cpu_temp_c = tc;
            wcsncpy(g_metrics.temp_source, tsrc, 63);
        }
    }

    MEMORYSTATUSEX ms;
    ZeroMemory(&ms, sizeof(ms));
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        const double GB = 1024.0 * 1024.0 * 1024.0;
        g_metrics.ram_total_gb = (double)ms.ullTotalPhys / GB;
        g_metrics.ram_free_gb  = (double)ms.ullAvailPhys / GB;
        g_metrics.ram_used_gb  = g_metrics.ram_total_gb - g_metrics.ram_free_gb;
        g_metrics.ram_pct      = ms.dwMemoryLoad;
    }

    SYSTEM_BATTERY_STATE sbs;
    ZeroMemory(&sbs, sizeof(sbs));
    g_metrics.bat_pct = -1;
    if (CallNtPowerInformation(SystemBatteryState, NULL, 0, &sbs, sizeof(sbs)) == 0) {
        g_metrics.ac_online   = sbs.AcOnLine != 0;
        g_metrics.charging    = sbs.Charging != 0;
        g_metrics.discharging = sbs.Discharging != 0;
        if (sbs.MaxCapacity > 0) {
            g_metrics.bat_pct = (int)((100ULL * sbs.RemainingCapacity + sbs.MaxCapacity / 2) / sbs.MaxCapacity);
            if (g_metrics.bat_pct > 100) g_metrics.bat_pct = 100;
        }
    }

    double hw_w = 0.0;
    wchar_t hw_lbl[64] = {0};
    if (read_hwinfo_gadget_power(&hw_w, hw_lbl, 64)) {
        g_metrics.has_power = TRUE;
        g_metrics.power_w = hw_w;
        g_metrics.power_from_hwinfo = TRUE;
        swprintf(g_metrics.power_source, 64, L"HWiNFO: %s", hw_lbl);
    } else if (read_hwinfo_power(&hw_w, hw_lbl, 64)) {
        g_metrics.has_power = TRUE;
        g_metrics.power_w = hw_w;
        g_metrics.power_from_hwinfo = TRUE;
        swprintf(g_metrics.power_source, 64, L"HWiNFO: %s", hw_lbl);
    } else if (sbs.BatteryPresent && sbs.Rate != 0 && (DWORD)sbs.Rate != 0x80000000U) {
        g_metrics.has_power = TRUE;
        g_metrics.power_w = fabs((double)(LONG)sbs.Rate) / 1000.0;
        g_metrics.power_from_hwinfo = FALSE;
        wcsncpy(g_metrics.power_source, sbs.Charging ? L"Batéria (nabíjanie)" : L"Batéria (vybíjanie)", 63);
    } else {
        g_metrics.has_power = FALSE;
        g_metrics.power_w = 0.0;
        g_metrics.power_from_hwinfo = FALSE;
        wcsncpy(g_metrics.power_source, sbs.AcOnLine ? L"AC (bez HWiNFO)" : L"N/A", 63);
    }
}

/* -------------------------------------------------------------------------
 * Localized Date/Time + Metric Placeholder Formatting
 * ------------------------------------------------------------------------- */

static int calc_iso_week(const SYSTEMTIME *st) {
    /* Sakamoto / ISO-8601 week calculation */
    static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int y = st->wYear, m = st->wMonth, d = st->wDay;
    BOOL leap = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    int doy = d;
    for (int i = 0; i < m - 1; i++) doy += mdays[i] + ((i == 1 && leap) ? 1 : 0);
    int iso_dow = (st->wDayOfWeek == 0) ? 7 : st->wDayOfWeek; /* 1=Mon..7=Sun */
    int wk = (doy - iso_dow + 10) / 7;
    if (wk < 1) return 52;
    if (wk > 52) {
        int total_days = leap ? 366 : 365;
        if ((total_days - doy) < (4 - iso_dow)) return 1;
    }
    return wk;
}

static void append_str(wchar_t *dst, size_t cap, size_t *pos, const wchar_t *src) {
    while (*src && *pos + 1 < cap) {
        dst[(*pos)++] = *src++;
    }
    dst[*pos] = L'\0';
}

static void format_line_ex(const wchar_t *fmt, const SYSTEMTIME *st, wchar_t *out, size_t cap, BOOL auto_color) {
    size_t pos = 0;
    out[0] = L'\0';
    int iso_dow = (st->wDayOfWeek == 0) ? 7 : st->wDayOfWeek; /* 1=Mon..7=Sun */

    for (const wchar_t *p = fmt; *p && pos + 1 < cap; p++) {
        if (*p == L'%' && p[1]) {
            p++;
            BOOL no_pad = FALSE;
            if (*p == L'#' && p[1]) {
                no_pad = TRUE;
                p++;
            }
            wchar_t tmp[64] = {0};
            switch (*p) {
                case L'H':
                    swprintf(tmp, 64, no_pad ? L"%u" : L"%02u", st->wHour);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'I': {
                    int h12 = st->wHour % 12;
                    if (h12 == 0) h12 = 12;
                    swprintf(tmp, 64, no_pad ? L"%d" : L"%02d", h12);
                    append_str(out, cap, &pos, tmp);
                    break;
                }
                case L'M':
                    swprintf(tmp, 64, no_pad ? L"%u" : L"%02u", st->wMinute);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'S':
                    swprintf(tmp, 64, no_pad ? L"%u" : L"%02u", st->wSecond);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'd':
                    swprintf(tmp, 64, no_pad ? L"%u" : L"%02u", st->wDay);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'm':
                    swprintf(tmp, 64, no_pad ? L"%u" : L"%02u", st->wMonth);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'Y':
                    swprintf(tmp, 64, L"%04u", st->wYear);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'y':
                    swprintf(tmp, 64, L"%02u", st->wYear % 100);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'a':
                    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT,
                        (LCTYPE)(LOCALE_SABBREVDAYNAME1 + (iso_dow - 1)), tmp, 64);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'A':
                    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT,
                        (LCTYPE)(LOCALE_SDAYNAME1 + (iso_dow - 1)), tmp, 64);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'b':
                    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT,
                        (LCTYPE)(LOCALE_SABBREVMONTHNAME1 + (st->wMonth - 1)), tmp, 64);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'B':
                    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT,
                        (LCTYPE)(LOCALE_SMONTHNAME1 + (st->wMonth - 1)), tmp, 64);
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'p':
                    append_str(out, cap, &pos, st->wHour < 12 ? L"AM" : L"PM");
                    break;
                case L'V':
                case L'W':
                    swprintf(tmp, 64, no_pad ? L"%d" : L"%02d", calc_iso_week(st));
                    append_str(out, cap, &pos, tmp);
                    break;
                case L'%':
                    out[pos++] = L'%';
                    out[pos] = L'\0';
                    break;
                default:
                    out[pos++] = L'%';
                    if (pos + 1 < cap) out[pos++] = *p;
                    out[pos] = L'\0';
                    break;
            }
        } else if (*p == L'{') {
            const wchar_t *end = wcschr(p, L'}');
            if (end && (end - p) < 32) {
                wchar_t key[32] = {0};
                wcsncpy(key, p + 1, (size_t)(end - p - 1));
                wchar_t tmp[64] = {0};
                BOOL matched = TRUE;
                if (wcscmp(key, L"ram_used") == 0) {
                    swprintf(tmp, 64, L"%.1f", g_metrics.ram_used_gb);
                } else if (wcscmp(key, L"ram_free") == 0) {
                    swprintf(tmp, 64, L"%.1f", g_metrics.ram_free_gb);
                } else if (wcscmp(key, L"ram_total") == 0) {
                    swprintf(tmp, 64, L"%.0f", g_metrics.ram_total_gb);
                } else if (wcscmp(key, L"ram_pct") == 0) {
                    swprintf(tmp, 64, L"%lu%%", g_metrics.ram_pct);
                } else if (wcscmp(key, L"power") == 0) {
                    if (g_metrics.has_power) {
                        swprintf(tmp, 64, L"%.1f W", g_metrics.power_w);
                    } else if (g_metrics.bat_pct >= 0) {
                        swprintf(tmp, 64, g_metrics.ac_online ? L"AC %d%%" : L"%d%%", g_metrics.bat_pct);
                    } else {
                        wcsncpy(tmp, L"-- W", 63);
                    }
                } else if (wcscmp(key, L"w") == 0 || wcscmp(key, L"power_val") == 0) {
                    if (g_metrics.has_power) swprintf(tmp, 64, L"%.1f", g_metrics.power_w);
                    else wcsncpy(tmp, L"--", 63);
                } else if (wcscmp(key, L"bat_pct") == 0) {
                    if (g_metrics.bat_pct >= 0) swprintf(tmp, 64, L"%d%%", g_metrics.bat_pct);
                    else wcsncpy(tmp, L"--%", 63);
                } else if (wcscmp(key, L"bat_val") == 0) {
                    if (g_metrics.bat_pct >= 0) swprintf(tmp, 64, L"%d", g_metrics.bat_pct);
                    else wcsncpy(tmp, L"--", 63);
                } else if (wcscmp(key, L"ram_pct_val") == 0) {
                    swprintf(tmp, 64, L"%lu", g_metrics.ram_pct);
                } else if (wcscmp(key, L"cpu_temp") == 0) {
                    if (g_metrics.has_cpu_temp) swprintf(tmp, 64, L"%.0f \x00B0" L"C", g_metrics.cpu_temp_c);
                    else wcsncpy(tmp, L"-- \x00B0" L"C", 63);
                } else if (wcscmp(key, L"temp") == 0 || wcscmp(key, L"cpu_temp_val") == 0) {
                    if (g_metrics.has_cpu_temp) swprintf(tmp, 64, L"%.0f", g_metrics.cpu_temp_c);
                    else wcsncpy(tmp, L"--", 63);
                } else if (wcscmp(key, L"fan") == 0) {
                    if (g_metrics.has_fan) swprintf(tmp, 64, L"%.0f RPM", g_metrics.fan_rpm);
                    else wcsncpy(tmp, L"-- RPM", 63);
                } else if (wcscmp(key, L"rpm") == 0 || wcscmp(key, L"fan_val") == 0) {
                    if (g_metrics.has_fan) swprintf(tmp, 64, L"%.0f", g_metrics.fan_rpm);
                    else wcsncpy(tmp, L"--", 63);
                } else if (wcscmp(key, L"rpm_k") == 0) {
                    if (g_metrics.has_fan) swprintf(tmp, 64, L"%.1f", g_metrics.fan_rpm / 1000.0);
                    else wcsncpy(tmp, L"--", 63);
                } else if (wcsncmp(key, L"hw:", 3) == 0 && key[3]) {
                    if (!lookup_hwinfo_gadget_entry(key + 3, tmp, 64)) {
                        wcsncpy(tmp, L"--", 63);
                    }
                } else if (wcsncmp(key, L"hw_val:", 7) == 0 && key[7]) {
                    const HwEntry *best = NULL;
                    for (int hi = 0; hi < g_metrics.hw_count; hi++) {
                        if (_wcsicmp(g_metrics.hw_entries[hi].label, key + 7) == 0) {
                            best = &g_metrics.hw_entries[hi]; break;
                        }
                        if (!best && ci_contains_wide(g_metrics.hw_entries[hi].label, key + 7)) {
                            best = &g_metrics.hw_entries[hi];
                        }
                    }
                    if (best && best->has_raw) {
                        if (wcsstr(best->value, L"mW") != NULL) swprintf(tmp, 64, L"%.1f", best->raw / 1000.0);
                        else if (wcsstr(best->value, L" W") != NULL) swprintf(tmp, 64, L"%.1f", best->raw);
                        else swprintf(tmp, 64, L"%.0f", best->raw);
                    } else {
                        wcsncpy(tmp, L"--", 63);
                    }
                } else {
                    matched = FALSE;
                }
                if (matched) {
                    const wchar_t *auto_tag = NULL;
                    if (auto_color) {
                        if (wcscmp(key, L"temp") == 0 || wcscmp(key, L"cpu_temp") == 0 || wcscmp(key, L"cpu_temp_val") == 0) {
                            auto_tag = L"at";
                        } else if (wcscmp(key, L"w") == 0 || wcscmp(key, L"power") == 0 || wcscmp(key, L"power_val") == 0) {
                            auto_tag = L"aw";
                        } else if (wcscmp(key, L"ram_used") == 0 || wcscmp(key, L"ram_pct") == 0 || wcscmp(key, L"ram_pct_val") == 0) {
                            auto_tag = L"ar";
                        } else if (wcscmp(key, L"rpm") == 0 || wcscmp(key, L"rpm_k") == 0 || wcscmp(key, L"fan") == 0 || wcscmp(key, L"fan_val") == 0) {
                            auto_tag = L"af";
                        }
                    }
                    if (auto_tag) {
                        wchar_t wrapped[96];
                        swprintf(wrapped, 96, L"<%s>%s</%s>", auto_tag, tmp, auto_tag);
                        append_str(out, cap, &pos, wrapped);
                    } else {
                        append_str(out, cap, &pos, tmp);
                    }
                    p = end;
                    continue;
                }
            }
            out[pos++] = *p;
            out[pos] = L'\0';
        } else {
            out[pos++] = *p;
            out[pos] = L'\0';
        }
    }
}

static void format_line(const wchar_t *fmt, const SYSTEMTIME *st, wchar_t *out, size_t cap) {
    format_line_ex(fmt, st, out, cap, FALSE);
}

/* -------------------------------------------------------------------------
 * Taskbar background sampling & Fullscreen detection
 * ------------------------------------------------------------------------- */

static COLORREF sample_taskbar_bg_near(HWND tray_hwnd, UINT dpi, const RECT *near_rect) {
    RECT tr = {0};
    if (!IsWindow(tray_hwnd) || !GetWindowRect(tray_hwnd, &tr)) {
        return g_light_theme ? RGB(238, 238, 238) : RGB(32, 32, 32);
    }

    HDC hdc = GetDC(NULL);
    if (!hdc) return g_light_theme ? RGB(238, 238, 238) : RGB(32, 32, 32);

    /* Sample 5 safe pixels along the top/bottom taskbar edges near near_rect and take median */
    int y_top = tr.top + dpi_scale(2, dpi);
    int y_bot = tr.bottom - dpi_scale(2, dpi);
    int x_l   = (near_rect && near_rect->left > tr.left + dpi_scale(16, dpi))
                ? (near_rect->left - dpi_scale(4, dpi))
                : (tr.left + dpi_scale(8, dpi));
    int x_r   = (near_rect && near_rect->right < tr.right - dpi_scale(6, dpi))
                ? (near_rect->right + dpi_scale(4, dpi))
                : (tr.right - dpi_scale(3, dpi));
    int x_l2  = x_l > tr.left + dpi_scale(8, dpi) ? (x_l - dpi_scale(4, dpi)) : x_l;

    POINT pts[5] = {
        { x_l,  y_top },
        { x_l,  y_bot },
        { x_l2, y_top },
        { x_r,  y_top },
        { x_r,  y_bot }
    };

    COLORREF samples[5];
    int lums[5];
    int cnt = 0;
    for (int i = 0; i < 5; i++) {
        COLORREF c = GetPixel(hdc, pts[i].x, pts[i].y);
        if (c != CLR_INVALID) {
            int lum = (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
            if ((g_light_theme && lum > 140) || (!g_light_theme && lum < 120)) {
                samples[cnt] = c;
                lums[cnt] = lum;
                cnt++;
            }
        }
    }
    ReleaseDC(NULL, hdc);

    if (cnt > 0) {
        /* Insertion sort by luminance and pick median to ignore stray icon/border pixels */
        for (int i = 1; i < cnt; i++) {
            COLORREF kc = samples[i];
            int kl = lums[i];
            int j = i - 1;
            while (j >= 0 && lums[j] > kl) {
                samples[j + 1] = samples[j];
                lums[j + 1] = lums[j];
                j--;
            }
            samples[j + 1] = kc;
            lums[j + 1] = kl;
        }
        return samples[cnt / 2];
    }
    return g_light_theme ? RGB(238, 238, 238) : RGB(32, 32, 32);
}

static COLORREF sample_taskbar_bg(const ClockInstance *ci) {
    return sample_taskbar_bg_near(ci->tray_hwnd, ci->dpi, &ci->rect);
}

static BOOL is_fullscreen_on_monitor(HMONITOR hmon) {
    if (!g_cfg.hide_fullscreen) return FALSE;
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg)) return FALSE;

    wchar_t cls[64] = {0};
    GetClassNameW(fg, cls, 64);
    if (wcscmp(cls, L"Progman") == 0 ||
        wcscmp(cls, L"WorkerW") == 0 ||
        wcscmp(cls, L"Shell_TrayWnd") == 0 ||
        wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
        wcscmp(cls, L"ClockPatoOverlay") == 0) {
        return FALSE;
    }

    HMONITOR fg_mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONULL);
    if (fg_mon != hmon) return FALSE;

    MONITORINFO mi = { .cbSize = sizeof(mi) };
    if (!GetMonitorInfoW(hmon, &mi)) return FALSE;

    RECT wr = {0};
    if (!GetWindowRect(fg, &wr)) return FALSE;

    return (wr.left <= mi.rcMonitor.left + 1 &&
            wr.top <= mi.rcMonitor.top + 1 &&
            wr.right >= mi.rcMonitor.right - 1 &&
            wr.bottom >= mi.rcMonitor.bottom - 1);
}

static BOOL is_taskbar_visible_on_monitor(HWND tray_hwnd, HMONITOR hmon) {
    if (!IsWindow(tray_hwnd) || !IsWindowVisible(tray_hwnd)) return FALSE;
    RECT tr = {0};
    if (!GetWindowRect(tray_hwnd, &tr)) return FALSE;
    MONITORINFO mi = { .cbSize = sizeof(mi) };
    if (!GetMonitorInfoW(hmon, &mi)) return FALSE;

    RECT inter = {0};
    if (!IntersectRect(&inter, &tr, &mi.rcMonitor)) return FALSE;
    int ih = inter.bottom - inter.top;
    int iw = inter.right - inter.left;
    return (ih >= 20 && iw >= 80);
}

static BOOL is_window_below_target(HWND hwnd, HWND target) {
    /* Walk upward in Z-order (GW_HWNDPREV): if we hit target, target is above hwnd. */
    HWND cur = GetWindow(hwnd, GW_HWNDPREV);
    int guard = 0;
    while (cur && guard++ < 512) {
        if (cur == target) return TRUE;
        cur = GetWindow(cur, GW_HWNDPREV);
    }
    return FALSE;
}

static void ensure_window_above_taskbar(HWND hwnd, HWND tray_hwnd) {
    if (!IsWindow(hwnd) || !IsWindow(tray_hwnd)) return;
    if (!is_window_below_target(hwnd, tray_hwnd)) return;

    /* Prefer inserting right above the taskbar so Start menu / popups stay on top */
    HWND above_tray = GetWindow(tray_hwnd, GW_HWNDPREV);
    if (above_tray && above_tray != hwnd) {
        SetWindowPos(hwnd, above_tray, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (!is_window_below_target(hwnd, tray_hwnd)) return;
    }
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void ensure_clock_above_taskbar(const ClockInstance *ci) {
    ensure_window_above_taskbar(ci->hwnd, ci->tray_hwnd);
}

/* -------------------------------------------------------------------------
 * Clock Fonts, Sizing & Painting (ClearType Double-Buffered)
 * ------------------------------------------------------------------------- */

static void recreate_clock_fonts(ClockInstance *ci) {
    if (ci->hfont) { DeleteObject(ci->hfont); ci->hfont = NULL; }
    if (ci->hfont_metrics) { DeleteObject(ci->hfont_metrics); ci->hfont_metrics = NULL; }
    if (ci->hfont_metrics_bold) { DeleteObject(ci->hfont_metrics_bold); ci->hfont_metrics_bold = NULL; }

    int h_main = -dpi_scale(g_cfg.font_size, ci->dpi);
    ci->hfont = CreateFontW(
        h_main, 0, 0, 0, g_cfg.font_weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
        g_cfg.font_name);

    ci->hfont_metrics = CreateFontW(
        h_main, 0, 0, 0, g_cfg.font_weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
        g_cfg.font_name);

    ci->hfont_metrics_bold = CreateFontW(
        h_main, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
        g_cfg.font_name);
}

/* -------------------------------------------------------------------------
 * Rich Text Metrics Renderer (<b>, <red>/<orange>/<green>/<blue>/<gray>, <#RRGGBB>,
 * and dynamic threshold tags <auto_temp>/<at>, <auto_w>/<aw>, <auto_ram>/<ar>, <auto_rpm>/<af>)
 * ------------------------------------------------------------------------- */

static COLORREF resolve_threshold_color(double val, double warn, double crit,
                                        COLORREF def_fg, BOOL light_bg, BOOL *out_bold) {
    if (val >= crit) {
        if (out_bold) *out_bold = TRUE;
        return light_bg ? RGB(196, 43, 28) : RGB(255, 107, 107);
    }
    if (val >= warn) {
        return light_bg ? RGB(202, 80, 16) : RGB(255, 179, 71);
    }
    return def_fg;
}

static BOOL parse_rich_tag(const wchar_t *tag, size_t len, BOOL light_bg, COLORREF def_fg,
                           BOOL *is_bold_open, BOOL *is_bold_close,
                           BOOL *is_color_open, BOOL *is_color_close,
                           COLORREF *out_color, BOOL *out_auto_bold) {
    *is_bold_open = *is_bold_close = *is_color_open = *is_color_close = *out_auto_bold = FALSE;
    if (len == 0 || len >= 24) return FALSE;
    wchar_t t[24];
    wcsncpy(t, tag, len);
    t[len] = L'\0';

    if (_wcsicmp(t, L"b") == 0)  { *is_bold_open = TRUE; return TRUE; }
    if (_wcsicmp(t, L"/b") == 0) { *is_bold_close = TRUE; return TRUE; }
    if (t[0] == L'/') {
        if (_wcsicmp(t, L"/") == 0 || _wcsicmp(t, L"/#") == 0 || _wcsicmp(t, L"/color") == 0 ||
            _wcsicmp(t, L"/red") == 0 || _wcsicmp(t, L"/orange") == 0 || _wcsicmp(t, L"/yellow") == 0 ||
            _wcsicmp(t, L"/green") == 0 || _wcsicmp(t, L"/blue") == 0 || _wcsicmp(t, L"/gray") == 0 ||
            _wcsicmp(t, L"/auto") == 0 || _wcsicmp(t, L"/auto_temp") == 0 || _wcsicmp(t, L"/at") == 0 ||
            _wcsicmp(t, L"/auto_w") == 0 || _wcsicmp(t, L"/aw") == 0 ||
            _wcsicmp(t, L"/auto_ram") == 0 || _wcsicmp(t, L"/ar") == 0 ||
            _wcsicmp(t, L"/auto_rpm") == 0 || _wcsicmp(t, L"/af") == 0) {
            *is_color_close = TRUE;
            return TRUE;
        }
        return FALSE;
    }

    if (t[0] == L'#' && len == 7) {
        unsigned int rgb = 0;
        if (swscanf(t + 1, L"%6x", &rgb) == 1) {
            *out_color = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
            *is_color_open = TRUE;
            return TRUE;
        }
        return FALSE;
    }
    if (_wcsicmp(t, L"red") == 0)    { *out_color = light_bg ? RGB(196, 43, 28)  : RGB(255, 107, 107); *is_color_open = TRUE; return TRUE; }
    if (_wcsicmp(t, L"orange") == 0) { *out_color = light_bg ? RGB(202, 80, 16)  : RGB(255, 179, 71);  *is_color_open = TRUE; return TRUE; }
    if (_wcsicmp(t, L"yellow") == 0) { *out_color = light_bg ? RGB(157, 93, 0)   : RGB(255, 217, 61);  *is_color_open = TRUE; return TRUE; }
    if (_wcsicmp(t, L"green") == 0)  { *out_color = light_bg ? RGB(16, 124, 16)  : RGB(108, 203, 95);  *is_color_open = TRUE; return TRUE; }
    if (_wcsicmp(t, L"blue") == 0)   { *out_color = light_bg ? RGB(0, 103, 192)  : RGB(96, 205, 255);  *is_color_open = TRUE; return TRUE; }
    if (_wcsicmp(t, L"gray") == 0)   { *out_color = light_bg ? RGB(102, 102, 102): RGB(168, 168, 168); *is_color_open = TRUE; return TRUE; }

    if (_wcsicmp(t, L"auto_temp") == 0 || _wcsicmp(t, L"at") == 0) {
        *out_color = g_metrics.has_cpu_temp
            ? resolve_threshold_color(g_metrics.cpu_temp_c, g_cfg.temp_warn, g_cfg.temp_crit, def_fg, light_bg, out_auto_bold)
            : def_fg;
        *is_color_open = TRUE;
        return TRUE;
    }
    if (_wcsicmp(t, L"auto_w") == 0 || _wcsicmp(t, L"aw") == 0) {
        *out_color = g_metrics.has_power
            ? resolve_threshold_color(g_metrics.power_w, g_cfg.power_warn, g_cfg.power_crit, def_fg, light_bg, out_auto_bold)
            : def_fg;
        *is_color_open = TRUE;
        return TRUE;
    }
    if (_wcsicmp(t, L"auto_ram") == 0 || _wcsicmp(t, L"ar") == 0) {
        *out_color = resolve_threshold_color((double)g_metrics.ram_pct, g_cfg.ram_warn, g_cfg.ram_crit, def_fg, light_bg, out_auto_bold);
        *is_color_open = TRUE;
        return TRUE;
    }
    if (_wcsicmp(t, L"auto_rpm") == 0 || _wcsicmp(t, L"af") == 0) {
        *out_color = g_metrics.has_fan
            ? resolve_threshold_color(g_metrics.fan_rpm, g_cfg.rpm_warn, g_cfg.rpm_crit, def_fg, light_bg, out_auto_bold)
            : def_fg;
        *is_color_open = TRUE;
        return TRUE;
    }
    return FALSE;
}

static int measure_rich_text(HDC hdc, HFONT f_norm, HFONT f_bold, const wchar_t *text) {
    if (!text || !text[0]) return 0;
    int bold_depth = 0;
    int auto_bold_stack[8] = {0};
    int col_sp = 0;
    int total_w = 0;
    HFONT old_f = (HFONT)SelectObject(hdc, f_norm);

    const wchar_t *p = text;
    while (*p) {
        if (*p == L'<') {
            const wchar_t *gt = wcschr(p + 1, L'>');
            if (gt) {
                BOOL bo, bc, co, cc, ab;
                COLORREF dummy_c = 0;
                if (parse_rich_tag(p + 1, (size_t)(gt - p - 1), TRUE, 0, &bo, &bc, &co, &cc, &dummy_c, &ab)) {
                    if (bo) bold_depth++;
                    else if (bc && bold_depth > 0) bold_depth--;
                    else if (co && col_sp < 8) auto_bold_stack[col_sp++] = ab ? 1 : 0;
                    else if (cc && col_sp > 0) col_sp--;
                    p = gt + 1;
                    continue;
                }
            }
        }
        const wchar_t *seg = p;
        p++;
        while (*p && *p != L'<') p++;
        BOOL is_b = (bold_depth > 0) || (col_sp > 0 && auto_bold_stack[col_sp - 1]);
        SelectObject(hdc, (is_b && f_bold) ? f_bold : f_norm);
        SIZE sz = {0};
        GetTextExtentPoint32W(hdc, seg, (int)(p - seg), &sz);
        total_w += sz.cx;
    }

    SelectObject(hdc, old_f);
    return total_w;
}

static void draw_rich_text(HDC hdc, HFONT f_norm, HFONT f_bold, COLORREF def_fg,
                           BOOL light_bg, const RECT *rc, const wchar_t *text) {
    if (!text || !text[0]) return;
    int total_w = measure_rich_text(hdc, f_norm, f_bold, text);
    int rc_w = rc->right - rc->left;
    int x = rc->left + (rc_w > total_w ? (rc_w - total_w) / 2 : 0);

    int bold_depth = 0;
    COLORREF col_stack[8];
    int auto_bold_stack[8] = {0};
    int col_sp = 0;
    HFONT old_f = (HFONT)SelectObject(hdc, f_norm);

    const wchar_t *p = text;
    while (*p && x < rc->right) {
        if (*p == L'<') {
            const wchar_t *gt = wcschr(p + 1, L'>');
            if (gt) {
                BOOL bo, bc, co, cc, ab;
                COLORREF nc = def_fg;
                if (parse_rich_tag(p + 1, (size_t)(gt - p - 1), light_bg, def_fg, &bo, &bc, &co, &cc, &nc, &ab)) {
                    if (bo) bold_depth++;
                    else if (bc && bold_depth > 0) bold_depth--;
                    else if (co && col_sp < 8) { col_stack[col_sp] = nc; auto_bold_stack[col_sp] = ab ? 1 : 0; col_sp++; }
                    else if (cc && col_sp > 0) col_sp--;
                    p = gt + 1;
                    continue;
                }
            }
        }
        const wchar_t *seg = p;
        p++;
        while (*p && *p != L'<') p++;
        int seg_len = (int)(p - seg);
        BOOL is_b = (bold_depth > 0) || (col_sp > 0 && auto_bold_stack[col_sp - 1]);
        COLORREF fg = (col_sp > 0) ? col_stack[col_sp - 1] : def_fg;

        SelectObject(hdc, (is_b && f_bold) ? f_bold : f_norm);
        SetTextColor(hdc, fg);
        SIZE sz = {0};
        GetTextExtentPoint32W(hdc, seg, seg_len, &sz);
        RECT sr = { x, rc->top, (x + sz.cx < rc->right) ? (x + sz.cx) : rc->right, rc->bottom };
        DrawTextW(hdc, seg, seg_len, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        x += sz.cx;
    }

    SelectObject(hdc, old_f);
}

static BOOL uia_rect_in_tray(const RECT *r, const RECT *tr) {
    if (!r || !tr) return FALSE;
    int w = r->right - r->left;
    int h = r->bottom - r->top;
    if (w < 20 || w > 400 || h <= 0) return FALSE;
    if (r->right <= tr->left || r->left >= tr->right) return FALSE;
    if (r->bottom <= tr->top - 4 || r->top >= tr->bottom + 4) return FALSE;
    return TRUE;
}

#define MAX_TRAY_BTNS 32

typedef struct {
    const RECT *tr;
    int  visited;
    RECT u_text;
    BOOL has_u_text;
    RECT r_dt;
    BOOL has_dt;
    RECT r_omni_left;
    BOOL has_omni_left;
    RECT r_nc;
    BOOL has_nc;
    RECT r_omni;
    BOOL has_omni;
    RECT tray_btns[MAX_TRAY_BTNS];
    int  tray_btn_count;
    RECT left_rects[MAX_LEFT_UIA_RECTS];
    int  left_rect_count;
} UiaTrayScan;

static void uia_scan_node(IUIAutomationTreeWalker *walker, IUIAutomationElement *el,
                          int depth, UiaTrayScan *st) {
    if (!el || depth > 8 || st->visited >= 256) return;
    st->visited++;

    BSTR cls = NULL;
    BSTR aid = NULL;
    IUIAutomationElement_get_CurrentClassName(el, &cls);
    IUIAutomationElement_get_CurrentAutomationId(el, &aid);

    /* Capture left-side Windows 11 taskbar widgets (Widgets/Weather, Start, Search, etc.) before skip_subtree */
    if (st->left_rect_count < MAX_LEFT_UIA_RECTS) {
        BOOL is_left_widget = FALSE;
        if (aid && (wcsstr(aid, L"Widget") != NULL ||
                    wcscmp(aid, L"StartButton") == 0 ||
                    wcscmp(aid, L"SearchButton") == 0 ||
                    wcscmp(aid, L"TaskViewButton") == 0)) {
            is_left_widget = TRUE;
        } else if (cls && (wcsstr(cls, L"Widgets") != NULL ||
                           wcsstr(cls, L"ExperienceToggle") != NULL ||
                           wcsstr(cls, L"SearchBox") != NULL ||
                           wcsstr(cls, L"TaskListButton") != NULL)) {
            is_left_widget = TRUE;
        }
        if (is_left_widget) {
            RECT cr = {0};
            int tr_w = st->tr->right - st->tr->left;
            if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr))) {
                int w = cr.right - cr.left;
                int h = cr.bottom - cr.top;
                if (w >= 16 && w < tr_w / 2 && h > 0 &&
                    cr.left >= st->tr->left - 4 && cr.left < st->tr->left + tr_w / 2 &&
                    cr.bottom > st->tr->top - 4 && cr.top < st->tr->bottom + 4) {
                    st->left_rects[st->left_rect_count++] = cr;
                }
            }
        }
    }

    BOOL skip_subtree = FALSE;
    if (cls && cls[0]) {
        if (wcscmp(cls, L"ReBarWindow32") == 0 ||
            wcscmp(cls, L"MSTaskSwWClass") == 0 ||
            wcscmp(cls, L"MSTaskListWClass") == 0 ||
            wcscmp(cls, L"TrayNotifyWnd") == 0 ||
            wcscmp(cls, L"TrayDummySearchControl") == 0 ||
            wcscmp(cls, L"#32770") == 0 ||
            wcsstr(cls, L"TaskList") != NULL ||
            wcsstr(cls, L"SearchBox") != NULL ||
            wcsstr(cls, L"ExperienceToggle") != NULL) {
            skip_subtree = TRUE;
        }
    }

    if (!skip_subtree) {
        if (aid && (wcscmp(aid, L"TimeInnerTextBlock") == 0 ||
                    wcscmp(aid, L"DateInnerTextBlock") == 0)) {
            RECT cr = {0};
            if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr)) &&
                cr.right > cr.left && cr.bottom > cr.top &&
                cr.right > st->tr->left && cr.left < st->tr->right &&
                cr.bottom > st->tr->top - 4 && cr.top < st->tr->bottom + 4) {
                if (!st->has_u_text) { st->u_text = cr; st->has_u_text = TRUE; }
                else { UnionRect(&st->u_text, &st->u_text, &cr); }
            }
        }

        if (cls && wcscmp(cls, L"SystemTray.DateTimeIconContent") == 0) {
            RECT cr = {0};
            if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr)) &&
                uia_rect_in_tray(&cr, st->tr)) {
                st->r_dt = cr;
                st->has_dt = TRUE;
            }
        }

        if (cls && wcscmp(cls, L"SystemTray.OmniButtonLeft") == 0) {
            RECT cr = {0};
            if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr)) &&
                uia_rect_in_tray(&cr, st->tr)) {
                st->r_omni_left = cr;
                st->has_omni_left = TRUE;
            }
        }

        if ((aid && wcscmp(aid, L"NotificationCenterButton") == 0) ||
            (cls && wcscmp(cls, L"ClockButton") == 0)) {
            RECT cr = {0};
            if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr)) &&
                uia_rect_in_tray(&cr, st->tr)) {
                st->r_nc = cr;
                st->has_nc = TRUE;
            }
        }

        if (cls && wcscmp(cls, L"SystemTray.OmniButton") == 0) {
            if (!(aid && wcscmp(aid, L"ControlCenterButton") == 0)) {
                RECT cr = {0};
                if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr)) &&
                    uia_rect_in_tray(&cr, st->tr)) {
                    if (!st->has_omni || cr.right > st->r_omni.right) {
                        st->r_omni = cr;
                        st->has_omni = TRUE;
                    }
                }
            }
        }

        if (st->tray_btn_count < MAX_TRAY_BTNS &&
            ((cls && wcsncmp(cls, L"SystemTray.", 11) == 0 &&
              wcscmp(cls, L"SystemTray.OmniButtonLeft") != 0 &&
              wcscmp(cls, L"SystemTray.DateTimeIconContent") != 0) ||
             (aid && (wcscmp(aid, L"SystemTrayIcon") == 0 ||
                      wcscmp(aid, L"ControlCenterButton") == 0 ||
                      wcscmp(aid, L"NotifyItemIcon") == 0)))) {
            RECT cr = {0};
            if (SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(el, &cr)) &&
                cr.right > cr.left && cr.bottom > cr.top &&
                (cr.right - cr.left) >= 8 && (cr.right - cr.left) <= 300 &&
                cr.right > st->tr->left && cr.left < st->tr->right &&
                cr.bottom > st->tr->top - 4 && cr.top < st->tr->bottom + 4) {
                st->tray_btns[st->tray_btn_count++] = cr;
            }
        }
    }

    if (cls) SysFreeString(cls);
    if (aid) SysFreeString(aid);

    if (skip_subtree) return;

    IUIAutomationElement *child = NULL;
    if (SUCCEEDED(IUIAutomationTreeWalker_GetFirstChildElement(walker, el, &child))) {
        while (child) {
            uia_scan_node(walker, child, depth + 1, st);
            IUIAutomationElement *next = NULL;
            IUIAutomationTreeWalker_GetNextSiblingElement(walker, child, &next);
            IUIAutomationElement_Release(child);
            child = next;
        }
    }
}

static BOOL detect_native_clock_rect(HWND tray_hwnd, RECT *out_rect,
                                     int *out_left_limit, BOOL *out_has_left_limit,
                                     int *out_right_limit, BOOL *out_has_right_limit,
                                     RECT *out_left_rects, int *out_left_count, int max_left) {
    if (out_has_left_limit) *out_has_left_limit = FALSE;
    if (out_has_right_limit) *out_has_right_limit = FALSE;
    if (out_left_count) *out_left_count = 0;
    if (!IsWindow(tray_hwnd) || !out_rect) return FALSE;
    RECT tr = {0};
    if (!GetWindowRect(tray_hwnd, &tr)) return FALSE;

    BOOL found = FALSE;
    if (g_uia) {
        IUIAutomationElement *root = NULL;
        if (SUCCEEDED(IUIAutomation_ElementFromHandle(g_uia, tray_hwnd, &root)) && root) {
            IUIAutomationTreeWalker *walker = NULL;
            if (SUCCEEDED(IUIAutomation_get_RawViewWalker(g_uia, &walker)) && walker) {
                UiaTrayScan st;
                ZeroMemory(&st, sizeof(st));
                st.tr = &tr;
                uia_scan_node(walker, root, 0, &st);
                IUIAutomationTreeWalker_Release(walker);

                if (out_left_rects && out_left_count && max_left > 0) {
                    int n = st.left_rect_count < max_left ? st.left_rect_count : max_left;
                    for (int i = 0; i < n; i++) out_left_rects[i] = st.left_rects[i];
                    *out_left_count = n;
                }

                if (st.has_u_text && uia_rect_in_tray(&st.u_text, &tr)) {
                    *out_rect = st.u_text;
                    found = TRUE;
                } else if (st.has_dt) {
                    *out_rect = st.r_dt;
                    found = TRUE;
                } else if (st.has_omni_left) {
                    *out_rect = st.r_omni_left;
                    found = TRUE;
                } else if (st.has_nc) {
                    *out_rect = st.r_nc;
                    found = TRUE;
                } else if (st.has_omni) {
                    *out_rect = st.r_omni;
                    found = TRUE;
                }

                if (found) {
                    int mid_x = (out_rect->left + out_rect->right) / 2;
                    int best_l = tr.left;
                    BOOL has_l = FALSE;
                    int best_r = tr.right;
                    BOOL has_r = FALSE;
                    for (int i = 0; i < st.tray_btn_count; i++) {
                        RECT b = st.tray_btns[i];
                        if (b.left <= mid_x && b.right >= mid_x) continue;
                        if (b.right <= out_rect->left + 4) {
                            if (!has_l || b.right > best_l) { best_l = b.right; has_l = TRUE; }
                        } else if (b.left >= out_rect->right - 4) {
                            if (!has_r || b.left < best_r) { best_r = b.left; has_r = TRUE; }
                        }
                    }
                    if (has_l && out_left_limit && out_has_left_limit) {
                        *out_left_limit = best_l;
                        *out_has_left_limit = TRUE;
                    }
                    if (has_r && out_right_limit && out_has_right_limit) {
                        *out_right_limit = best_r;
                        *out_has_right_limit = TRUE;
                    }
                }
            }
            IUIAutomationElement_Release(root);
        }
    }

    if (!found) {
        HWND notify = FindWindowExW(tray_hwnd, NULL, L"TrayNotifyWnd", NULL);
        HWND clk = notify ? FindWindowExW(notify, NULL, L"TrayClockWClass", NULL) : NULL;
        if (!clk) clk = FindWindowExW(tray_hwnd, NULL, L"ClockButton", NULL);
        RECT cr = {0};
        if (clk && GetWindowRect(clk, &cr) && uia_rect_in_tray(&cr, &tr)) {
            *out_rect = cr;
            found = TRUE;
        }
    }

    return found;
}

static void compute_clock_rect(ClockInstance *ci, RECT *out_rect) {
    RECT tr = {0};
    GetWindowRect(ci->tray_hwnd, &tr);

    HDC hdc = GetDC(ci->hwnd);
    SIZE s1 = {0}, s2 = {0}, sm1 = {0}, sm2 = {0};
    if (hdc) {
        HFONT old = (HFONT)SelectObject(hdc, ci->hfont);
        if (ci->cur_l1[0]) GetTextExtentPoint32W(hdc, ci->cur_l1, (int)wcslen(ci->cur_l1), &s1);
        if (ci->cur_l2[0]) GetTextExtentPoint32W(hdc, ci->cur_l2, (int)wcslen(ci->cur_l2), &s2);
        if (g_cfg.show_metrics) {
            sm1.cx = measure_rich_text(hdc, ci->hfont_metrics, ci->hfont_metrics_bold, ci->cur_m1);
            sm2.cx = measure_rich_text(hdc, ci->hfont_metrics, ci->hfont_metrics_bold, ci->cur_m2);
        }
        SelectObject(hdc, old);
        ReleaseDC(ci->hwnd, hdc);
    }

    int text_w = (s1.cx > s2.cx ? s1.cx : s2.cx);
    int pad_x = dpi_scale(g_cfg.padding_x, ci->dpi);
    int clock_w = text_w + pad_x * 2;
    int min_w = dpi_scale(g_cfg.min_width, ci->dpi);
    if (clock_w < min_w) clock_w = min_w;

    int cfg_right_off = ci->is_primary ? g_cfg.primary_right_offset : g_cfg.secondary_right_offset;
    int off_x = dpi_scale(g_cfg.offset_x, ci->dpi);
    int off_y = dpi_scale(g_cfg.offset_y, ci->dpi);
    int margin_v = dpi_scale(3, ci->dpi);

    if (cfg_right_off < 0 && ci->has_native_rect) {
        int pad_nat = dpi_scale(5, ci->dpi);
        int nat_w = (ci->native_rect.right - ci->native_rect.left) + pad_nat * 2;
        if (clock_w < nat_w) clock_w = nat_w;
        out_rect->right = ci->native_rect.right + pad_nat + off_x;
        if (ci->has_right_limit && off_x == 0 && out_rect->right > ci->right_limit - 1) {
            int min_r = ci->native_rect.right + dpi_scale(2, ci->dpi);
            int lim_r = ci->right_limit - 1;
            out_rect->right = (lim_r >= min_r) ? lim_r : min_r;
        }
        if (out_rect->right > tr.right - 2) out_rect->right = tr.right - 2;
    } else {
        int fallback_off = (cfg_right_off >= 0) ? cfg_right_off : (ci->is_primary ? 14 : 8);
        out_rect->right = tr.right - dpi_scale(fallback_off, ci->dpi) + off_x;
    }

    int total_w = clock_w;
    BOOL inline_metrics = (g_cfg.show_metrics && !ci->is_primary);
    if (inline_metrics) {
        int mw = (sm1.cx > sm2.cx ? sm1.cx : sm2.cx) + dpi_scale(14, ci->dpi);
        total_w += mw;
    }

    out_rect->left   = out_rect->right - total_w;
    if (cfg_right_off < 0 && ci->has_native_rect && ci->has_left_limit && !inline_metrics &&
        off_x == 0 && out_rect->left < ci->left_limit + 1) {
        /* Never overlap the sibling icon to the left of the clock (e.g. battery/ControlCenter when bell is present);
         * paint_clock will auto-fit font size if the formatted text is wider than the available slot. */
        int target_left = ci->left_limit + 1;
        int min_slot_w = dpi_scale(44, ci->dpi);
        if (out_rect->right - target_left >= min_slot_w) {
            out_rect->left = target_left;
        }
    }
    out_rect->top    = tr.top + margin_v + off_y;
    out_rect->bottom = tr.bottom - margin_v + off_y;
}

typedef struct {
    HWND notify_hwnd;
    int  tray_w;
    int  mw;
    int  gap;
    BOOL from_left;
    int  left_anchor;
    int  right_anchor;
    BOOL moved;
} MetricsAvoidCtx;

static void metrics_avoid_rect(MetricsAvoidCtx *ctx, const RECT *r) {
    if (ctx->from_left) {
        int cand_l = ctx->left_anchor;
        int cand_r = ctx->left_anchor + ctx->mw;
        if (r->left < cand_r && r->right > cand_l - ctx->gap) {
            int new_anchor = r->right + ctx->gap;
            if (new_anchor > ctx->left_anchor) {
                ctx->left_anchor = new_anchor;
                ctx->moved = TRUE;
            }
        }
    } else {
        int cand_l = ctx->right_anchor - ctx->mw;
        int cand_r = ctx->right_anchor;
        if (r->right > cand_l && r->left < cand_r + ctx->gap) {
            int new_anchor = r->left - ctx->gap;
            if (new_anchor < ctx->right_anchor) {
                ctx->right_anchor = new_anchor;
                ctx->moved = TRUE;
            }
        }
    }
}

typedef struct {
    MetricsAvoidCtx *mctx;
    RECT             tray_rect;
    DWORD            self_pid;
} TopWidgetAvoidCtx;

static BOOL CALLBACK enum_top_widgets_avoid(HWND hwnd, LPARAM lp) {
    TopWidgetAvoidCtx *tctx = (TopWidgetAvoidCtx *)lp;
    if (!IsWindowVisible(hwnd)) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == tctx->self_pid) return TRUE;

    RECT r = {0};
    if (!GetWindowRect(hwnd, &r)) return TRUE;
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    int tr_w = tctx->tray_rect.right - tctx->tray_rect.left;
    int tr_h = tctx->tray_rect.bottom - tctx->tray_rect.top;
    /* Only consider compact floating widgets sitting inside the taskbar band */
    if (w <= 12 || h <= 12 || w >= tr_w / 2 || h > tr_h + 16) return TRUE;
    if (r.top < tctx->tray_rect.top - 12 || r.bottom > tctx->tray_rect.bottom + 12) return TRUE;
    if (r.right <= tctx->tray_rect.left || r.left >= tctx->tray_rect.right) return TRUE;

    wchar_t cls[64] = {0};
    GetClassNameW(hwnd, cls, 64);
    if (wcscmp(cls, L"Shell_TrayWnd") == 0 ||
        wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
        wcscmp(cls, L"ClockPatoOverlay") == 0 ||
        wcscmp(cls, L"tooltips_class32") == 0) {
        return TRUE;
    }

    metrics_avoid_rect(tctx->mctx, &r);
    return TRUE;
}

static BOOL CALLBACK enum_tray_children_avoid(HWND hwnd, LPARAM lp) {
    MetricsAvoidCtx *ctx = (MetricsAvoidCtx *)lp;
    if (hwnd == ctx->notify_hwnd || !IsWindowVisible(hwnd)) return TRUE;

    RECT r = {0};
    if (!GetWindowRect(hwnd, &r)) return TRUE;
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    if (w <= 10 || h <= 10 || w >= ctx->tray_w / 2) return TRUE;

    /* Skip standard shell container classes */
    wchar_t cls[64] = {0};
    GetClassNameW(hwnd, cls, 64);
    if (wcscmp(cls, L"ReBarWindow32") == 0 ||
        wcscmp(cls, L"MSTaskSwWClass") == 0 ||
        wcscmp(cls, L"MSTaskListWClass") == 0 ||
        wcscmp(cls, L"TrayNotifyWnd") == 0 ||
        wcscmp(cls, L"TrayDummySearchControl") == 0 ||
        wcsstr(cls, L"DesktopWindow") != NULL ||
        wcsstr(cls, L"Xaml") != NULL) {
        return TRUE;
    }

    metrics_avoid_rect(ctx, &r);
    return TRUE;
}

static BOOL compute_metrics_rect(ClockInstance *ci, RECT *out_rect) {
    if (!ci->is_primary || !g_cfg.show_metrics) return FALSE;
    RECT tr = {0};
    if (!GetWindowRect(ci->tray_hwnd, &tr)) return FALSE;

    HWND notify = FindWindowExW(ci->tray_hwnd, NULL, L"TrayNotifyWnd", NULL);
    RECT nr = {0};
    if (g_cfg.metrics_pos == METRICS_POS_RIGHT) {
        if (!notify || !GetWindowRect(notify, &nr) || nr.left <= tr.left + 80) return FALSE;
    }

    HDC hdc = GetDC(ci->hwnd_metrics ? ci->hwnd_metrics : ci->hwnd);
    SIZE sm1 = {0}, sm2 = {0};
    if (hdc) {
        sm1.cx = measure_rich_text(hdc, ci->hfont_metrics, ci->hfont_metrics_bold, ci->cur_m1);
        sm2.cx = measure_rich_text(hdc, ci->hfont_metrics, ci->hfont_metrics_bold, ci->cur_m2);
        ReleaseDC(ci->hwnd_metrics ? ci->hwnd_metrics : ci->hwnd, hdc);
    }

    int mw = (sm1.cx > sm2.cx ? sm1.cx : sm2.cx) + dpi_scale(14, ci->dpi);
    int min_mw = dpi_scale(54, ci->dpi);
    if (mw < min_mw) mw = min_mw;

    int gap = dpi_scale(6, ci->dpi);
    int margin_v = dpi_scale(3, ci->dpi);
    int off_y = dpi_scale(g_cfg.offset_y, ci->dpi);

    if (g_cfg.metrics_pos == METRICS_POS_LEFT) {
        MetricsAvoidCtx ctx = {
            .notify_hwnd  = notify,
            .tray_w       = tr.right - tr.left,
            .mw           = mw,
            .gap          = gap,
            .from_left    = TRUE,
            .left_anchor  = tr.left + dpi_scale(4, ci->dpi),
            .right_anchor = 0,
            .moved        = FALSE
        };
        TopWidgetAvoidCtx tctx = { .mctx = &ctx, .tray_rect = tr, .self_pid = GetCurrentProcessId() };
        for (int pass = 0; pass < 6; pass++) {
            ctx.moved = FALSE;
            EnumChildWindows(ci->tray_hwnd, enum_tray_children_avoid, (LPARAM)&ctx);
            EnumWindows(enum_top_widgets_avoid, (LPARAM)&tctx);
            for (int ui = 0; ui < ci->left_uia_count; ui++) {
                metrics_avoid_rect(&ctx, &ci->left_uia_rects[ui]);
            }
            if (!ctx.moved) break;
        }
        out_rect->left   = ctx.left_anchor;
        out_rect->right  = out_rect->left + mw;
        out_rect->top    = tr.top + margin_v + off_y;
        out_rect->bottom = tr.bottom - margin_v + off_y;
        return (out_rect->right < tr.right - dpi_scale(120, ci->dpi));
    }

    MetricsAvoidCtx ctx = {
        .notify_hwnd  = notify,
        .tray_w       = tr.right - tr.left,
        .mw           = mw,
        .gap          = gap,
        .from_left    = FALSE,
        .left_anchor  = 0,
        .right_anchor = nr.left - gap,
        .moved        = FALSE
    };
    TopWidgetAvoidCtx tctx = { .mctx = &ctx, .tray_rect = tr, .self_pid = GetCurrentProcessId() };
    for (int pass = 0; pass < 6; pass++) {
        ctx.moved = FALSE;
        EnumChildWindows(ci->tray_hwnd, enum_tray_children_avoid, (LPARAM)&ctx);
        EnumWindows(enum_top_widgets_avoid, (LPARAM)&tctx);
        if (!ctx.moved) break;
    }

    out_rect->right  = ctx.right_anchor;
    out_rect->left   = out_rect->right - mw;
    out_rect->top    = tr.top + margin_v + off_y;
    out_rect->bottom = tr.bottom - margin_v + off_y;
    return (out_rect->left > tr.left + dpi_scale(40, ci->dpi));
}

static COLORREF adjust_color(COLORREF c, int delta) {
    int r = (int)GetRValue(c) + delta;
    int g = (int)GetGValue(c) + delta;
    int b = (int)GetBValue(c) + delta;
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return RGB(r, g, b);
}

static void draw_clock_line_autofit(HDC mem, const ClockInstance *ci, const wchar_t *text, RECT *rc) {
    if (!text || !text[0]) return;
    int avail_w = (rc->right - rc->left) - dpi_scale(4, ci->dpi);
    SIZE sz = {0};
    GetTextExtentPoint32W(mem, text, (int)wcslen(text), &sz);
    if (avail_w > 16 && sz.cx > avail_w) {
        int base_h = dpi_scale(g_cfg.font_size, ci->dpi);
        int min_h  = dpi_scale(8, ci->dpi);
        int fit_h  = MulDiv(base_h, avail_w, sz.cx);
        if (fit_h < min_h) fit_h = min_h;
        if (fit_h < base_h) {
            HFONT hfit = CreateFontW(-fit_h, 0, 0, 0, g_cfg.font_weight, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, g_cfg.font_name);
            if (hfit) {
                HFONT prev = (HFONT)SelectObject(mem, hfit);
                DrawTextW(mem, text, -1, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(mem, prev);
                DeleteObject(hfit);
                return;
            }
        }
    }
    DrawTextW(mem, text, -1, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static void paint_clock(ClockInstance *ci, HDC hdc) {
    RECT rc;
    GetClientRect(ci->hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP old_bmp = (HBITMAP)SelectObject(mem, bmp);

    COLORREF bg = ci->bg_valid ? ci->bg_color : (g_light_theme ? RGB(238, 238, 238) : RGB(32, 32, 32));
    HBRUSH hbr_bg = CreateSolidBrush(bg);
    FillRect(mem, &rc, hbr_bg);
    DeleteObject(hbr_bg);

    if (ci->hovered) {
        COLORREF hov = g_light_theme ? adjust_color(bg, 14) : adjust_color(bg, 18);
        COLORREF brd = g_light_theme ? adjust_color(bg, -14) : adjust_color(bg, 28);
        HBRUSH hbr_h = CreateSolidBrush(hov);
        HPEN hpen_h = CreatePen(PS_SOLID, 1, brd);
        HBRUSH old_br = (HBRUSH)SelectObject(mem, hbr_h);
        HPEN old_pn = (HPEN)SelectObject(mem, hpen_h);
        int rad = dpi_scale(6, ci->dpi);
        RoundRect(mem, 0, 0, w, h, rad, rad);
        SelectObject(mem, old_br);
        SelectObject(mem, old_pn);
        DeleteObject(hbr_h);
        DeleteObject(hpen_h);
    }

    SetBkMode(mem, TRANSPARENT);
    COLORREF fg = g_light_theme ? RGB(0, 0, 0) : RGB(248, 248, 248);
    COLORREF fg_sub = g_light_theme ? RGB(0, 0, 0) : RGB(220, 220, 220);

    int clock_left = 0;
    BOOL inline_metrics = (g_cfg.show_metrics && !ci->is_primary);
    if (inline_metrics) {
        int sm1_w = measure_rich_text(mem, ci->hfont_metrics, ci->hfont_metrics_bold, ci->cur_m1);
        int sm2_w = measure_rich_text(mem, ci->hfont_metrics, ci->hfont_metrics_bold, ci->cur_m2);
        int mw = (sm1_w > sm2_w ? sm1_w : sm2_w) + dpi_scale(10, ci->dpi);

        RECT rm1 = { dpi_scale(4, ci->dpi), dpi_scale(2, ci->dpi), mw, h / 2 };
        RECT rm2 = { dpi_scale(4, ci->dpi), h / 2, mw, h - dpi_scale(2, ci->dpi) };
        draw_rich_text(mem, ci->hfont_metrics, ci->hfont_metrics_bold, fg_sub, g_light_theme, &rm1, ci->cur_m1);
        draw_rich_text(mem, ci->hfont_metrics, ci->hfont_metrics_bold, fg_sub, g_light_theme, &rm2, ci->cur_m2);

        /* Subtle vertical separator */
        int sep_x = mw + dpi_scale(2, ci->dpi);
        HPEN hsep = CreatePen(PS_SOLID, 1, g_light_theme ? adjust_color(bg, -24) : adjust_color(bg, 26));
        HPEN old_p = (HPEN)SelectObject(mem, hsep);
        MoveToEx(mem, sep_x, dpi_scale(8, ci->dpi), NULL);
        LineTo(mem, sep_x, h - dpi_scale(8, ci->dpi));
        SelectObject(mem, old_p);
        DeleteObject(hsep);

        clock_left = sep_x + dpi_scale(2, ci->dpi);
    }

    HFONT old_font = (HFONT)SelectObject(mem, ci->hfont);
    SetTextColor(mem, fg);
    BOOL has_l2 = ci->cur_l2[0] != L'\0';
    if (has_l2) {
        int vpad = dpi_scale(2, ci->dpi);
        RECT r1 = { clock_left, vpad, w, h / 2 + dpi_scale(1, ci->dpi) };
        RECT r2 = { clock_left, h / 2 - dpi_scale(1, ci->dpi), w, h - vpad };
        draw_clock_line_autofit(mem, ci, ci->cur_l1, &r1);
        draw_clock_line_autofit(mem, ci, ci->cur_l2, &r2);
    } else {
        RECT r1 = { clock_left, 0, w, h };
        draw_clock_line_autofit(mem, ci, ci->cur_l1, &r1);
    }
    SelectObject(mem, old_font);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

static void paint_metrics(ClockInstance *ci, HDC hdc) {
    RECT rc;
    GetClientRect(ci->hwnd_metrics, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP old_bmp = (HBITMAP)SelectObject(mem, bmp);

    COLORREF bg = ci->metrics_bg_valid ? ci->metrics_bg
                  : (ci->bg_valid ? ci->bg_color : (g_light_theme ? RGB(238, 238, 238) : RGB(32, 32, 32)));
    HBRUSH hbr_bg = CreateSolidBrush(bg);
    FillRect(mem, &rc, hbr_bg);
    DeleteObject(hbr_bg);

    if (ci->metrics_hovered) {
        COLORREF hov = g_light_theme ? adjust_color(bg, 14) : adjust_color(bg, 18);
        COLORREF brd = g_light_theme ? adjust_color(bg, -14) : adjust_color(bg, 28);
        HBRUSH hbr_h = CreateSolidBrush(hov);
        HPEN hpen_h = CreatePen(PS_SOLID, 1, brd);
        HBRUSH old_br = (HBRUSH)SelectObject(mem, hbr_h);
        HPEN old_pn = (HPEN)SelectObject(mem, hpen_h);
        int rad = dpi_scale(6, ci->dpi);
        RoundRect(mem, 0, 0, w, h, rad, rad);
        SelectObject(mem, old_br);
        SelectObject(mem, old_pn);
        DeleteObject(hbr_h);
        DeleteObject(hpen_h);
    }

    SetBkMode(mem, TRANSPARENT);
    COLORREF fg_sub = g_light_theme ? RGB(0, 0, 0) : RGB(248, 248, 248);

    int vpad = dpi_scale(2, ci->dpi);
    RECT rm1 = { dpi_scale(4, ci->dpi), vpad, w - dpi_scale(4, ci->dpi), h / 2 + dpi_scale(1, ci->dpi) };
    RECT rm2 = { dpi_scale(4, ci->dpi), h / 2 - dpi_scale(1, ci->dpi), w - dpi_scale(4, ci->dpi), h - vpad };
    draw_rich_text(mem, ci->hfont_metrics, ci->hfont_metrics_bold, fg_sub, g_light_theme, &rm1, ci->cur_m1);
    draw_rich_text(mem, ci->hfont_metrics, ci->hfont_metrics_bold, fg_sub, g_light_theme, &rm2, ci->cur_m2);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

/* -------------------------------------------------------------------------
 * Portable Self-Update via GitHub Releases (WinHTTP)
 * ------------------------------------------------------------------------- */

typedef struct {
    BOOL    manual;
    DWORD   http_status;
    BOOL    has_update;
    wchar_t latest_tag[64];
    char    asset_id[32];
    char    download_url[512];
} UpdateCheckResult;

static volatile LONG g_update_in_progress = 0;

static void get_effective_gh_token(wchar_t *out, size_t cap) {
    out[0] = L'\0';
    if (g_cfg.github_token[0]) {
        wcsncpy(out, g_cfg.github_token, cap - 1);
        out[cap - 1] = L'\0';
        return;
    }
    GetEnvironmentVariableW(L"CLOCK_PATO_GH_TOKEN", out, (DWORD)cap);
}

static void parse_semver_nums(const wchar_t *s, int *maj, int *min, int *pat) {
    *maj = *min = *pat = 0;
    if (!s) return;
    while (*s == L'v' || *s == L'V' || *s == L' ') s++;
    swscanf(s, L"%d.%d.%d", maj, min, pat);
}

static int compare_semver_wide(const wchar_t *a, const wchar_t *b) {
    int a1, a2, a3, b1, b2, b3;
    parse_semver_nums(a, &a1, &a2, &a3);
    parse_semver_nums(b, &b1, &b2, &b3);
    if (a1 != b1) return (a1 > b1) ? 1 : -1;
    if (a2 != b2) return (a2 > b2) ? 1 : -1;
    if (a3 != b3) return (a3 > b3) ? 1 : -1;
    return 0;
}

static BOOL json_extract_string(const char *start, const char *limit, const char *key, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(start, pat);
    if (!p || (limit && p >= limit)) return FALSE;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return FALSE;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && (!limit || p < limit) && i + 1 < cap) {
        if (*p == '\\' && p[1]) p++;
        out[i++] = *p++;
    }
    out[i] = '\0';
    return (i > 0);
}

static BOOL json_extract_digits(const char *start, const char *limit, const char *key, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(start, pat);
    if (!p || (limit && p >= limit)) return FALSE;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n') p++;
    size_t i = 0;
    while (*p >= '0' && *p <= '9' && (!limit || p < limit) && i + 1 < cap) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return (i > 0);
}

static BOOL winhttp_get_text(const wchar_t *host, const wchar_t *path,
                             const wchar_t *token, const wchar_t *accept,
                             BOOL no_redirect, DWORD *out_status,
                             char **out_body, size_t *out_len,
                             wchar_t *out_location, size_t loc_cap) {
    if (out_status) *out_status = 0;
    if (out_body) *out_body = NULL;
    if (out_len) *out_len = 0;
    if (out_location && loc_cap > 0) out_location[0] = L'\0';

    HINTERNET hSess = WinHttpOpen(L"clock-pato/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) return FALSE;
    WinHttpSetTimeouts(hSess, 8000, 8000, 15000, 20000);

    HINTERNET hConn = WinHttpConnect(hSess, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) { WinHttpCloseHandle(hSess); return FALSE; }

    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path, NULL,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) { WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSess); return FALSE; }

    if (no_redirect) {
        DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
    }

    wchar_t hdrs[512] = {0};
    if (accept && accept[0]) {
        swprintf(hdrs + wcslen(hdrs), 512 - wcslen(hdrs), L"Accept: %s\r\n", accept);
    }
    if (token && token[0]) {
        swprintf(hdrs + wcslen(hdrs), 512 - wcslen(hdrs), L"Authorization: Bearer %s\r\n", token);
    }
    if (hdrs[0]) {
        WinHttpAddRequestHeaders(hReq, hdrs, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    BOOL ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(hReq, NULL);
    if (ok) {
        DWORD status = 0, ssz = sizeof(status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
        if (out_status) *out_status = status;

        if (out_location && loc_cap > 0) {
            DWORD lsz = (DWORD)(loc_cap * sizeof(wchar_t));
            if (!WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION,
                    WINHTTP_HEADER_NAME_BY_INDEX, out_location, &lsz, WINHTTP_NO_HEADER_INDEX)) {
                out_location[0] = L'\0';
            }
        }

        if (out_body && status == 200) {
            size_t cap = 16384, len = 0;
            char *buf = (char *)malloc(cap);
            if (buf) {
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    if (len + avail + 1 > cap) {
                        size_t ncap = (cap * 2 > len + avail + 1) ? cap * 2 : (len + avail + 4096);
                        if (ncap > 2 * 1024 * 1024) break;
                        char *nb = (char *)realloc(buf, ncap);
                        if (!nb) break;
                        buf = nb;
                        cap = ncap;
                    }
                    DWORD got = 0;
                    if (!WinHttpReadData(hReq, buf + len, avail, &got) || got == 0) break;
                    len += got;
                }
                buf[len] = '\0';
                *out_body = buf;
                if (out_len) *out_len = len;
            }
        }
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    WinHttpCloseHandle(hSess);
    return ok;
}

static const char *find_json_obj_end(const char *obj_start) {
    if (!obj_start || *obj_start != '{') return NULL;
    int depth = 0;
    BOOL in_str = FALSE;
    for (const char *p = obj_start; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == '"') in_str = FALSE;
        } else {
            if (*p == '"') in_str = TRUE;
            else if (*p == '{') depth++;
            else if (*p == '}') {
                depth--;
                if (depth == 0) return p;
            }
        }
    }
    return NULL;
}

static void show_help_dialog(HWND owner) {
    const wchar_t *help_txt =
        L"Formát času a dátumu (1. a 2. riadok):\n"
        L"  %#H / %H   hodina bez nuly (9) / s nulou (09)\n"
        L"  %M, %S     minúty, sekundy   |   %I, %p   12h + AM/PM\n"
        L"  %#d, %#m   deň, mesiac       |   %Y / %y  2026 / 26\n"
        L"  %a / %A    deň v týždni skratka (po) / celý (pondelok)\n"
        L"  %b / %B    mesiac skratka / celý   |   %V  ISO týždeň\n\n"
        L"Placeholdery metrík (bez jednotiek):\n"
        L"  {ram_used}  {ram_free}  {ram_total}  {ram_pct_val}\n"
        L"  {w} (spotreba W)   {temp} (CPU °C)   {bat_val}\n"
        L"  {rpm} (ventilátor) {rpm_k} (tisíce, napr. 2.3)  {hw_val:Názov}\n\n"
        L"Placeholdery metrík (s jednotkou):\n"
        L"  {ram_pct}  {power}  {bat_pct}  {cpu_temp}  {fan}  {hw:Názov}\n\n"
        L"Štýlové tagy (tučné písmo, farby, prahy):\n"
        L"  <b>...</b>  tučné   |   <red> <orange> <yellow> <green> <blue> <gray> <#RRGGBB>\n"
        L"  <auto_temp> <auto_w> <auto_ram> <auto_rpm>  dynamické farby podľa prahu\n\n"
        L"Tipy:\n"
        L"  • Odsadenie -1 = automatické zarovnanie nad natívne hodiny.\n"
        L"  • HWiNFO bez 12h limitu: Sensor Settings → HWiNFO Gadget.\n\n"
        L"Chceš otvoriť kompletnú online dokumentáciu na GitHube?";

    if (MessageBoxW(owner, help_txt, L"clock-pato — Pomocník a parametre",
            MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND) == IDYES) {
        ShellExecuteW(NULL, L"open",
            L"https://github.com/pato7/clock-pato#configuration-clock-patoini",
            NULL, NULL, SW_SHOWNORMAL);
    }
}

static BOOL winhttp_download_url_to_file(const wchar_t *url, const wchar_t *dest_path) {
    URL_COMPONENTSW uc;
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {0};
    wchar_t *path = (wchar_t *)calloc(4096, sizeof(wchar_t));
    wchar_t *extra = (wchar_t *)calloc(4096, sizeof(wchar_t));
    if (!path || !extra) {
        free(path); free(extra);
        return FALSE;
    }
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath  = path; uc.dwUrlPathLength  = 4096;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) {
        free(path); free(extra);
        return FALSE;
    }

    wchar_t *full_path = (wchar_t *)calloc(8192, sizeof(wchar_t));
    if (!full_path) {
        free(path); free(extra);
        return FALSE;
    }
    swprintf(full_path, 8192, L"%s%s", path, extra);
    free(path);
    free(extra);

    HINTERNET hSess = WinHttpOpen(L"clock-pato/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) { free(full_path); return FALSE; }
    WinHttpSetTimeouts(hSess, 10000, 10000, 20000, 60000);

    HINTERNET hConn = WinHttpConnect(hSess, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) { WinHttpCloseHandle(hSess); free(full_path); return FALSE; }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", full_path, NULL,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    free(full_path);
    if (!hReq) { WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSess); return FALSE; }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    BOOL ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(hReq, NULL);
    DWORD status = 0, ssz = sizeof(status);
    if (ok) {
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) ok = FALSE;
    }

    BOOL file_ok = FALSE;
    if (ok) {
        HANDLE hf = CreateFileW(dest_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf != INVALID_HANDLE_VALUE) {
            BYTE chunk[16384];
            DWORD total = 0;
            BOOL mz_ok = FALSE;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(hReq, &avail) || avail == 0) break;
                if (avail > sizeof(chunk)) avail = sizeof(chunk);
                DWORD got = 0;
                if (!WinHttpReadData(hReq, chunk, avail, &got) || got == 0) break;
                if (total == 0 && got >= 2 && chunk[0] == 'M' && chunk[1] == 'Z') mz_ok = TRUE;
                DWORD wr = 0;
                if (!WriteFile(hf, chunk, got, &wr, NULL) || wr != got) { total = 0; break; }
                total += got;
            }
            CloseHandle(hf);
            if (mz_ok && total >= 32768) {
                file_ok = TRUE;
            } else {
                DeleteFileW(dest_path);
            }
        }
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    WinHttpCloseHandle(hSess);
    return file_ok;
}

static void show_tray_balloon(const wchar_t *title, const wchar_t *msg) {
    if (!g_tray_added) return;
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_host_hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    wcsncpy(nid.szInfoTitle, title, 63);
    wcsncpy(nid.szInfo, msg, 255);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

static void cleanup_old_update_binary(void) {
    wchar_t exe[MAX_PATH] = {0}, old_exe[MAX_PATH + 8] = {0};
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH) || !exe[0]) return;
    swprintf(old_exe, MAX_PATH + 8, L"%s.old", exe);
    for (int i = 0; i < 6; i++) {
        if (GetFileAttributesW(old_exe) == INVALID_FILE_ATTRIBUTES) break;
        if (DeleteFileW(old_exe)) break;
        Sleep(250);
    }
}

static BOOL perform_self_update(const UpdateCheckResult *res) {
    wchar_t exe[MAX_PATH] = {0}, new_exe[MAX_PATH + 8] = {0}, old_exe[MAX_PATH + 8] = {0};
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH) || !exe[0]) return FALSE;
    swprintf(new_exe, MAX_PATH + 8, L"%s.new", exe);
    swprintf(old_exe, MAX_PATH + 8, L"%s.old", exe);

    wchar_t *dl_url = (wchar_t *)calloc(4096, sizeof(wchar_t));
    if (!dl_url) return FALSE;
    wchar_t token[128] = {0};
    get_effective_gh_token(token, 128);

    if (token[0] && res->asset_id[0]) {
        /* Resolve authenticated GitHub API asset redirect to presigned URL */
        wchar_t apath[256];
        swprintf(apath, 256, L"/repos/pato7/clock-pato/releases/assets/%hs", res->asset_id);
        DWORD st = 0;
        winhttp_get_text(L"api.github.com", apath, token, L"application/octet-stream",
            TRUE, &st, NULL, NULL, dl_url, 4096);
    }
    if (!dl_url[0] && res->download_url[0]) {
        MultiByteToWideChar(CP_UTF8, 0, res->download_url, -1, dl_url, 4096);
    }
    if (!dl_url[0]) {
        free(dl_url);
        return FALSE;
    }

    BOOL dl_ok = winhttp_download_url_to_file(dl_url, new_exe);
    free(dl_url);
    if (!dl_ok) {
        return FALSE;
    }

    /* Portable Windows self-replace: rename running exe -> .old, move .new -> exe */
    DeleteFileW(old_exe);
    if (!MoveFileExW(exe, old_exe, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(new_exe);
        return FALSE;
    }
    if (!MoveFileExW(new_exe, exe, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old_exe, exe, MOVEFILE_REPLACE_EXISTING);
        DeleteFileW(new_exe);
        return FALSE;
    }

    wchar_t cmd[MAX_PATH + 32];
    swprintf(cmd, MAX_PATH + 32, L"\"%s\" --updated", exe);
    STARTUPINFOW si = { .cb = sizeof(si) };
    PROCESS_INFORMATION pi = {0};
    if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        PostQuitMessage(0);
        return TRUE;
    }
    return FALSE;
}

static DWORD WINAPI update_check_thread(LPVOID param) {
    BOOL manual = (param != NULL);
    UpdateCheckResult *res = (UpdateCheckResult *)calloc(1, sizeof(UpdateCheckResult));
    if (!res) {
        InterlockedExchange(&g_update_in_progress, 0);
        return 0;
    }
    res->manual = manual;

    wchar_t token[128] = {0};
    get_effective_gh_token(token, 128);

    char *body = NULL;
    size_t blen = 0;
    winhttp_get_text(L"api.github.com", L"/repos/pato7/clock-pato/releases/latest",
        token, L"application/vnd.github+json", FALSE, &res->http_status, &body, &blen, NULL, 0);

    if (body && res->http_status == 200) {
        char tag_utf8[64] = {0};
        if (json_extract_string(body, NULL, "tag_name", tag_utf8, sizeof(tag_utf8))) {
            MultiByteToWideChar(CP_UTF8, 0, tag_utf8, -1, res->latest_tag, 64);
            if (compare_semver_wide(res->latest_tag, APP_VERSION) > 0) {
                res->has_update = TRUE;
            }
        }
        /* Find matching architecture asset in assets array */
        const char *assets = strstr(body, "\"assets\"");
        if (assets) {
            char name_pat[128];
            snprintf(name_pat, sizeof(name_pat), "\"name\":\"%s\"", UPDATE_ASSET_NAME);
            const char *hit = strstr(assets, name_pat);
            if (!hit) {
                snprintf(name_pat, sizeof(name_pat), "\"name\": \"%s\"", UPDATE_ASSET_NAME);
                hit = strstr(assets, name_pat);
            }
            if (hit) {
                /* Walk back to the opening '{' of the asset object and match its balanced closing '}' */
                const char *obj_start = hit;
                while (obj_start > assets && *obj_start != '{') obj_start--;
                const char *obj_end = find_json_obj_end(obj_start);
                json_extract_digits(obj_start, hit, "id", res->asset_id, sizeof(res->asset_id));
                json_extract_string(hit, obj_end, "browser_download_url", res->download_url, sizeof(res->download_url));
            }
        }
        if (!res->download_url[0] && tag_utf8[0]) {
            snprintf(res->download_url, sizeof(res->download_url),
                "https://github.com/pato7/clock-pato/releases/download/%s/%s",
                tag_utf8, UPDATE_ASSET_NAME);
        }
    }
    if (body) free(body);

    if (g_host_hwnd && IsWindow(g_host_hwnd)) {
        PostMessageW(g_host_hwnd, WM_UPDATE_RESULT, 0, (LPARAM)res);
    } else {
        free(res);
    }
    InterlockedExchange(&g_update_in_progress, 0);
    return 0;
}

static void start_update_check(BOOL manual) {
    if (InterlockedCompareExchange(&g_update_in_progress, 1, 0) != 0) return;
    HANDLE ht = CreateThread(NULL, 0, update_check_thread, manual ? (LPVOID)1 : NULL, 0, NULL);
    if (ht) CloseHandle(ht);
    else InterlockedExchange(&g_update_in_progress, 0);
}

/* -------------------------------------------------------------------------
 * Context Menu
 * ------------------------------------------------------------------------- */

static void show_context_menu(HWND owner, POINT pt) {
    HMENU hm = CreatePopupMenu();
    AppendMenuW(hm, MF_STRING, ID_MENU_SETTINGS, L"Nastavenia...");
    AppendMenuW(hm, MF_STRING, ID_MENU_COPY,     L"Kopírovať čas a dátum");
    AppendMenuW(hm, MF_STRING | (g_cfg.show_metrics ? MF_CHECKED : 0),
                ID_MENU_METRICS, L"Zobraziť RAM / spotrebu");
    AppendMenuW(hm, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hm, MF_STRING, ID_MENU_REFRESH,  L"Obnoviť pozíciu a farbu");
    AppendMenuW(hm, MF_STRING, ID_MENU_RELOAD,   L"Znovu načítať clock-pato.ini");
    AppendMenuW(hm, MF_STRING, ID_MENU_EDIT_INI, L"Otvoriť clock-pato.ini");
    AppendMenuW(hm, MF_STRING, ID_MENU_UPDATE,   L"Skontrolovať aktualizácie...");
    AppendMenuW(hm, MF_STRING, ID_MENU_HELP,     L"Pomocník / Dokumentácia...");
    AppendMenuW(hm, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hm, MF_STRING, ID_MENU_EXIT,     L"Ukončiť clock-pato");

    SetForegroundWindow(owner);
    UINT cmd = TrackPopupMenu(hm, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                              pt.x, pt.y, 0, owner, NULL);
    DestroyMenu(hm);

    switch (cmd) {
        case ID_MENU_SETTINGS:
            open_settings_dialog();
            break;
        case ID_MENU_COPY: {
            SYSTEMTIME st;
            GetLocalTime(&st);
            wchar_t l1[128], l2[128], full[260];
            format_line(g_cfg.line1, &st, l1, 128);
            format_line(g_cfg.line2, &st, l2, 128);
            swprintf(full, 260, L"%s %s", l1, l2);
            copy_text_to_clipboard(full);
            break;
        }
        case ID_MENU_METRICS:
            g_cfg.show_metrics = !g_cfg.show_metrics;
            save_config();
            update_all_clocks(TRUE);
            break;
        case ID_MENU_REFRESH:
            g_last_bg_sample = 0;
            g_light_theme = is_light_taskbar_theme();
            rebuild_clocks();
            break;
        case ID_MENU_RELOAD:
            load_config();
            sync_tray_icon();
            rebuild_clocks();
            break;
        case ID_MENU_EDIT_INI:
            ShellExecuteW(NULL, L"open", g_ini_path, NULL, NULL, SW_SHOWNORMAL);
            break;
        case ID_MENU_UPDATE:
            start_update_check(TRUE);
            break;
        case ID_MENU_HELP:
            show_help_dialog(owner);
            break;
        case ID_MENU_EXIT:
            PostQuitMessage(0);
            break;
    }
}

/* -------------------------------------------------------------------------
 * Clock Overlay Window Procedure
 * ------------------------------------------------------------------------- */

static ClockInstance *find_clock_by_hwnd(HWND hwnd) {
    for (int i = 0; i < g_clock_count; i++) {
        if (g_clocks[i].hwnd == hwnd || g_clocks[i].hwnd_metrics == hwnd) {
            return &g_clocks[i];
        }
    }
    return NULL;
}

static LRESULT CALLBACK clock_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ClockInstance *ci = find_clock_by_hwnd(hwnd);
    BOOL is_metrics = (ci && hwnd == ci->hwnd_metrics);

    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (ci) {
                if (is_metrics) paint_metrics(ci, hdc);
                else paint_clock(ci, hdc);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEMOVE:
            if (ci) {
                BOOL *hov = is_metrics ? &ci->metrics_hovered : &ci->hovered;
                if (!*hov) {
                    *hov = TRUE;
                    TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
                    TrackMouseEvent(&tme);
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;

        case WM_MOUSELEAVE:
            if (ci) {
                BOOL *hov = is_metrics ? &ci->metrics_hovered : &ci->hovered;
                if (*hov) {
                    *hov = FALSE;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;

        case WM_LBUTTONUP:
            if (is_metrics) {
                open_settings_dialog();
            } else if (g_cfg.left_click == CLICK_CALENDAR) {
                trigger_windows_calendar();
            } else if (g_cfg.left_click == CLICK_COPY && ci) {
                wchar_t full[260];
                swprintf(full, 260, L"%s %s", ci->cur_l1, ci->cur_l2);
                copy_text_to_clipboard(full);
            }
            return 0;

        case WM_MBUTTONUP:
            if (ci) {
                wchar_t full[260];
                swprintf(full, 260, L"%s %s", ci->cur_l1, ci->cur_l2);
                copy_text_to_clipboard(full);
            }
            return 0;

        case WM_RBUTTONUP: {
            POINT pt;
            GetCursorPos(&pt);
            show_context_menu(g_host_hwnd, pt);
            return 0;
        }

        case WM_DPICHANGED:
            if (ci) {
                ci->dpi = HIWORD(wp);
                recreate_clock_fonts(ci);
                update_all_clocks(TRUE);
            }
            return 0;

        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* -------------------------------------------------------------------------
 * Clock Discovery & Updates
 * ------------------------------------------------------------------------- */

static void destroy_all_clocks(void) {
    for (int i = 0; i < g_clock_count; i++) {
        if (g_clocks[i].hwnd_tip) DestroyWindow(g_clocks[i].hwnd_tip);
        if (g_clocks[i].hwnd) DestroyWindow(g_clocks[i].hwnd);
        if (g_clocks[i].hwnd_metrics_tip) DestroyWindow(g_clocks[i].hwnd_metrics_tip);
        if (g_clocks[i].hwnd_metrics) DestroyWindow(g_clocks[i].hwnd_metrics);
        if (g_clocks[i].hfont) DeleteObject(g_clocks[i].hfont);
        if (g_clocks[i].hfont_metrics) DeleteObject(g_clocks[i].hfont_metrics);
        if (g_clocks[i].hfont_metrics_bold) DeleteObject(g_clocks[i].hfont_metrics_bold);
    }
    ZeroMemory(g_clocks, sizeof(g_clocks));
    g_clock_count = 0;
}

static void add_clock_for_taskbar(HWND tray_hwnd, BOOL is_primary) {
    if (g_clock_count >= MAX_CLOCKS || !IsWindow(tray_hwnd)) return;

    ClockInstance *ci = &g_clocks[g_clock_count];
    ZeroMemory(ci, sizeof(*ci));
    ci->tray_hwnd = tray_hwnd;
    ci->is_primary = is_primary;
    ci->hmon = MonitorFromWindow(tray_hwnd, MONITOR_DEFAULTTONEAREST);
    ci->dpi = GetDpiForWindow(tray_hwnd);
    if (!ci->dpi) ci->dpi = 96;

    /* Owned by tray_hwnd so Win32 atomically keeps the overlay above the taskbar (zero flicker) */
    ci->hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"ClockPatoOverlay",
        L"clock-pato",
        WS_POPUP,
        0, 0, 100, 40,
        tray_hwnd, NULL, g_hinst, NULL);
    if (!ci->hwnd) return;

    /* Native tooltip attached to overlay */
    ci->hwnd_tip = CreateWindowExW(
        WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
        WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        ci->hwnd, NULL, g_hinst, NULL);
    if (ci->hwnd_tip) {
        SendMessageW(ci->hwnd_tip, TTM_SETMAXTIPWIDTH, 0, 420);
        TTTOOLINFOW ti = {0};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
        ti.hwnd = ci->hwnd;
        ti.uId = (UINT_PTR)ci->hwnd;
        ti.lpszText = ci->tip_text;
        SendMessageW(ci->hwnd_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }

    if (is_primary) {
        ci->metrics_hidden = TRUE;
        ci->hwnd_metrics = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"ClockPatoOverlay",
            L"clock-pato-metrics",
            WS_POPUP,
            0, 0, 80, 40,
            tray_hwnd, NULL, g_hinst, NULL);
        if (ci->hwnd_metrics) {
            ci->hwnd_metrics_tip = CreateWindowExW(
                WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                ci->hwnd_metrics, NULL, g_hinst, NULL);
            if (ci->hwnd_metrics_tip) {
                SendMessageW(ci->hwnd_metrics_tip, TTM_SETMAXTIPWIDTH, 0, 420);
                TTTOOLINFOW ti = {0};
                ti.cbSize = sizeof(ti);
                ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
                ti.hwnd = ci->hwnd_metrics;
                ti.uId = (UINT_PTR)ci->hwnd_metrics;
                ti.lpszText = ci->tip_text;
                SendMessageW(ci->hwnd_metrics_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
            }
        }
    }

    recreate_clock_fonts(ci);
    g_clock_count++;
}

static BOOL CALLBACK enum_secondary_trays(HWND hwnd, LPARAM lp) {
    (void)lp;
    wchar_t cls[64] = {0};
    GetClassNameW(hwnd, cls, 64);
    if (wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        add_clock_for_taskbar(hwnd, FALSE);
    }
    return TRUE;
}

static void rebuild_clocks(void) {
    destroy_all_clocks();
    g_light_theme = is_light_taskbar_theme();

    if (g_cfg.monitors == MON_ALL || g_cfg.monitors == MON_PRIMARY) {
        HWND primary = FindWindowW(L"Shell_TrayWnd", NULL);
        if (primary) add_clock_for_taskbar(primary, TRUE);
    }
    if (g_cfg.monitors == MON_ALL || g_cfg.monitors == MON_SECONDARY) {
        EnumWindows(enum_secondary_trays, 0);
    }
    g_last_bg_sample = 0;
    update_all_clocks(TRUE);
}

static void update_all_clocks(BOOL force_layout) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    refresh_sys_metrics();

    wchar_t l1[128], l2[128], m1[256], m2[256];
    format_line(g_cfg.line1, &st, l1, 128);
    format_line(g_cfg.line2, &st, l2, 128);
    if (g_cfg.show_metrics) {
        format_line_ex(g_cfg.metrics_line1, &st, m1, 256, g_cfg.auto_color_metrics);
        format_line_ex(g_cfg.metrics_line2, &st, m2, 256, g_cfg.auto_color_metrics);
    } else {
        m1[0] = L'\0';
        m2[0] = L'\0';
    }

    /* Full tooltip string */
    wchar_t full_date[128];
    format_line(L"%A, %#d. %B %Y  (týždeň %V)", &st, full_date, 128);
    wchar_t pwr_line[128];
    if (g_metrics.has_power) {
        swprintf(pwr_line, 128, L"Spotreba: %.1f W (%s)", g_metrics.power_w, g_metrics.power_source);
    } else {
        swprintf(pwr_line, 128, L"Spotreba: %s", g_metrics.power_source);
    }
    wchar_t bat_part[48] = {0};
    if (g_metrics.bat_pct >= 0) {
        swprintf(bat_part, 48, L" | Batéria: %d%%", g_metrics.bat_pct);
    }

    ULONGLONG now = GetTickCount64();
    BOOL resample_bg = force_layout || !g_last_bg_sample || (now - g_last_bg_sample) >= 5000;
    if (resample_bg) g_last_bg_sample = now;

    BOOL any_invalid_tray = FALSE;
    for (int i = 0; i < g_clock_count; i++) {
        ClockInstance *ci = &g_clocks[i];
        if (!IsWindow(ci->tray_hwnd) || !IsWindow(ci->hwnd)) {
            any_invalid_tray = TRUE;
            continue;
        }

        BOOL text_changed = (wcscmp(ci->cur_l1, l1) != 0) ||
                            (wcscmp(ci->cur_l2, l2) != 0) ||
                            (wcscmp(ci->cur_m1, m1) != 0) ||
                            (wcscmp(ci->cur_m2, m2) != 0);
        wcsncpy(ci->cur_l1, l1, 127);
        wcsncpy(ci->cur_l2, l2, 127);
        wcsncpy(ci->cur_m1, m1, 255); ci->cur_m1[255] = L'\0';
        wcsncpy(ci->cur_m2, m2, 255); ci->cur_m2[255] = L'\0';

        swprintf(ci->tip_text, 512,
            L"%s\nRAM: %.1f / %.1f GB (voľné %.1f GB, %lu%%)\n%s%s",
            full_date,
            g_metrics.ram_used_gb, g_metrics.ram_total_gb, g_metrics.ram_free_gb, g_metrics.ram_pct,
            pwr_line, bat_part);
        if (g_metrics.has_cpu_temp || g_metrics.has_fan) {
            size_t cur_len = wcslen(ci->tip_text);
            if (g_metrics.has_cpu_temp && g_metrics.has_fan) {
                if (g_metrics.temp_source[0]) {
                    swprintf(ci->tip_text + cur_len, 512 - cur_len,
                        L"\nTeplota: %.0f \x00B0" L"C (%s) | Ventilátor: %.0f RPM",
                        g_metrics.cpu_temp_c, g_metrics.temp_source, g_metrics.fan_rpm);
                } else {
                    swprintf(ci->tip_text + cur_len, 512 - cur_len,
                        L"\nTeplota: %.0f \x00B0" L"C | Ventilátor: %.0f RPM",
                        g_metrics.cpu_temp_c, g_metrics.fan_rpm);
                }
            } else if (g_metrics.has_cpu_temp) {
                if (g_metrics.temp_source[0]) {
                    swprintf(ci->tip_text + cur_len, 512 - cur_len,
                        L"\nTeplota: %.0f \x00B0" L"C (%s)", g_metrics.cpu_temp_c, g_metrics.temp_source);
                } else {
                    swprintf(ci->tip_text + cur_len, 512 - cur_len,
                        L"\nTeplota: %.0f \x00B0" L"C", g_metrics.cpu_temp_c);
                }
            } else {
                swprintf(ci->tip_text + cur_len, 512 - cur_len,
                    L"\nVentilátor: %.0f RPM", g_metrics.fan_rpm);
            }
        }
        for (int hi = 0; hi < g_metrics.hw_count; hi++) {
            const HwEntry *he = &g_metrics.hw_entries[hi];
            if (g_metrics.power_from_hwinfo && g_cfg.hwinfo_sensor[0] &&
                _wcsicmp(he->label, g_cfg.hwinfo_sensor) == 0) {
                continue;
            }
            size_t cur_len = wcslen(ci->tip_text);
            if (cur_len + 80 < 512) {
                swprintf(ci->tip_text + cur_len, 512 - cur_len, L"\n%s: %s", he->label, he->value);
            }
        }
        if (ci->hwnd_tip) {
            TTTOOLINFOW ti = {0};
            ti.cbSize = sizeof(ti);
            ti.hwnd = ci->hwnd;
            ti.uId = (UINT_PTR)ci->hwnd;
            ti.lpszText = ci->tip_text;
            SendMessageW(ci->hwnd_tip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
        }
        if (ci->hwnd_metrics_tip && ci->hwnd_metrics) {
            TTTOOLINFOW ti = {0};
            ti.cbSize = sizeof(ti);
            ti.hwnd = ci->hwnd_metrics;
            ti.uId = (UINT_PTR)ci->hwnd_metrics;
            ti.lpszText = ci->tip_text;
            SendMessageW(ci->hwnd_metrics_tip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
        }

        BOOL should_hide = !is_taskbar_visible_on_monitor(ci->tray_hwnd, ci->hmon) ||
                           is_fullscreen_on_monitor(ci->hmon);
        if (should_hide) {
            if (!ci->hidden) {
                ShowWindow(ci->hwnd, SW_HIDE);
                ci->hidden = TRUE;
            }
            if (ci->hwnd_metrics && !ci->metrics_hidden) {
                ShowWindow(ci->hwnd_metrics, SW_HIDE);
                ci->metrics_hidden = TRUE;
            }
            continue;
        }

        int cfg_right_off = ci->is_primary ? g_cfg.primary_right_offset : g_cfg.secondary_right_offset;
        BOOL need_uia = (cfg_right_off < 0) ||
                        (ci->is_primary && g_cfg.show_metrics && g_cfg.metrics_pos == METRICS_POS_LEFT);
        if (need_uia && (force_layout || !ci->last_uia_ms || (now - ci->last_uia_ms) >= 4000)) {
            ci->last_uia_ms = now;
            RECT nat = {0};
            int llim = 0, rlim = 0;
            BOOL has_llim = FALSE, has_rlim = FALSE;
            RECT lrects[MAX_LEFT_UIA_RECTS];
            int lcnt = 0;
            BOOL nat_ok = detect_native_clock_rect(ci->tray_hwnd, &nat,
                &llim, &has_llim, &rlim, &has_rlim,
                lrects, &lcnt, MAX_LEFT_UIA_RECTS);
            for (int li = 0; li < lcnt; li++) ci->left_uia_rects[li] = lrects[li];
            ci->left_uia_count = lcnt;
            if (nat_ok) {
                ci->native_rect = nat;
                ci->has_native_rect = TRUE;
                ci->left_limit = llim;
                ci->has_left_limit = has_llim;
                ci->right_limit = rlim;
                ci->has_right_limit = has_rlim;
            }
        }

        RECT nr;
        compute_clock_rect(ci, &nr);
        BOOL rect_changed = !EqualRect(&nr, &ci->rect);
        if (force_layout || rect_changed || ci->hidden) {
            ci->rect = nr;
            SetWindowPos(ci->hwnd, HWND_TOPMOST,
                nr.left, nr.top, nr.right - nr.left, nr.bottom - nr.top,
                SWP_NOACTIVATE | SWP_SHOWWINDOW);
            ci->hidden = FALSE;
        } else {
            ensure_clock_above_taskbar(ci);
        }

        if (resample_bg && !ci->hovered) {
            COLORREF new_bg = sample_taskbar_bg(ci);
            if (!ci->bg_valid || new_bg != ci->bg_color) {
                ci->bg_color = new_bg;
                ci->bg_valid = TRUE;
                text_changed = TRUE;
            }
        }

        if (text_changed || force_layout || rect_changed) {
            InvalidateRect(ci->hwnd, NULL, FALSE);
        }

        /* Separate metrics widget on primary taskbar (placed safely left of TrayNotifyWnd) */
        if (ci->hwnd_metrics) {
            RECT mr = {0};
            if (g_cfg.show_metrics && compute_metrics_rect(ci, &mr)) {
                BOOL m_rect_changed = !EqualRect(&mr, &ci->metrics_rect);
                if (force_layout || m_rect_changed || ci->metrics_hidden) {
                    ci->metrics_rect = mr;
                    SetWindowPos(ci->hwnd_metrics, HWND_TOPMOST,
                        mr.left, mr.top, mr.right - mr.left, mr.bottom - mr.top,
                        SWP_NOACTIVATE | SWP_SHOWWINDOW);
                    ci->metrics_hidden = FALSE;
                } else {
                    ensure_window_above_taskbar(ci->hwnd_metrics, ci->tray_hwnd);
                }

                BOOL m_redraw = text_changed || force_layout || m_rect_changed;
                if (resample_bg && !ci->metrics_hovered) {
                    COLORREF new_mbg = sample_taskbar_bg_near(ci->tray_hwnd, ci->dpi, &ci->metrics_rect);
                    if (!ci->metrics_bg_valid || new_mbg != ci->metrics_bg) {
                        ci->metrics_bg = new_mbg;
                        ci->metrics_bg_valid = TRUE;
                        m_redraw = TRUE;
                    }
                }
                if (m_redraw) {
                    InvalidateRect(ci->hwnd_metrics, NULL, FALSE);
                }
            } else if (!ci->metrics_hidden) {
                ShowWindow(ci->hwnd_metrics, SW_HIDE);
                ci->metrics_hidden = TRUE;
            }
        }
    }

    if (any_invalid_tray) {
        rebuild_clocks();
    }
}

static void schedule_next_second_tick(void) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    UINT delay = 1005 - st.wMilliseconds;
    if (delay < 50) delay = 50;
    if (delay > 1050) delay = 1050;
    SetTimer(g_host_hwnd, TIMER_TICK, delay, NULL);
}

/* -------------------------------------------------------------------------
 * System Tray Icon
 * ------------------------------------------------------------------------- */

static void sync_tray_icon(void) {
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_host_hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = g_app_icon;
    swprintf(nid.szTip, 128, L"clock-pato %s", APP_VERSION);

    if (g_cfg.tray_icon) {
        if (!g_tray_added) {
            if (Shell_NotifyIconW(NIM_ADD, &nid)) g_tray_added = TRUE;
        } else {
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        }
    } else if (g_tray_added) {
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_tray_added = FALSE;
    }
}

/* -------------------------------------------------------------------------
 * Modern Windows 11 Native Settings Dialog
 * ------------------------------------------------------------------------- */

typedef struct {
    HFONT    font_body;
    HFONT    font_bold;
    HFONT    font_small;
    HFONT    font_prev;
    HFONT    font_prev_m;
    HFONT    font_prev_m_bold;
    HBRUSH   br_bg;
    HBRUSH   br_card;
    HBRUSH   br_edit;
    COLORREF c_bg;
    COLORREF c_card;
    COLORREF c_border;
    COLORREF c_edit_bg;
    COLORREF c_text;
    COLORREF c_muted;
    COLORREF c_accent;
    COLORREF c_accent_txt;
    BOOL     dark;
    UINT     dpi;
    RECT     cards[4];
    RECT     preview_box;
    int      client_w;
    int      client_h;
} SettingsUiState;

static SettingsUiState g_sui;

static BOOL is_chk_id(int id) {
    return (id == IDC_CHK_FULLSCR || id == IDC_CHK_TRAY ||
            id == IDC_CHK_AUTOST || id == IDC_CHK_METRICS ||
            id == IDC_CHK_AUTOCOLOR);
}

static BOOL get_chk_state(HWND dlg, int id) {
    HWND h = GetDlgItem(dlg, id);
    return h ? (GetWindowLongPtrW(h, GWLP_USERDATA) != 0) : FALSE;
}

static void update_metrics_controls_enabled(HWND dlg) {
    BOOL en = get_chk_state(dlg, IDC_CHK_METRICS);
    EnableWindow(GetDlgItem(dlg, IDC_CB_MPOS), en);
    EnableWindow(GetDlgItem(dlg, IDC_ED_MLINE1), en);
    EnableWindow(GetDlgItem(dlg, IDC_ED_MLINE2), en);
    EnableWindow(GetDlgItem(dlg, IDC_ED_HWINFO), en);
}

static void read_settings_from_ui(HWND dlg) {
    GetDlgItemTextW(dlg, IDC_ED_LINE1, g_cfg.line1, 128);
    GetDlgItemTextW(dlg, IDC_ED_LINE2, g_cfg.line2, 128);
    int mon_idx = (int)SendDlgItemMessageW(dlg, IDC_CB_MONITORS, CB_GETCURSEL, 0, 0);
    g_cfg.monitors = (mon_idx == 1) ? MON_PRIMARY : (mon_idx == 2) ? MON_SECONDARY : MON_ALL;

    BOOL ok = FALSE;
    int fs = (int)GetDlgItemInt(dlg, IDC_ED_FONTSIZE, &ok, TRUE);
    if (ok && fs >= 8 && fs <= 28) g_cfg.font_size = fs;

    int pro = (int)GetDlgItemInt(dlg, IDC_ED_PROFF, &ok, TRUE);
    if (ok) g_cfg.primary_right_offset = pro;
    int sco = (int)GetDlgItemInt(dlg, IDC_ED_SECOFF, &ok, TRUE);
    if (ok) g_cfg.secondary_right_offset = sco;
    int ox = (int)GetDlgItemInt(dlg, IDC_ED_OFFX, &ok, TRUE);
    if (ok) g_cfg.offset_x = ox;
    int oy = (int)GetDlgItemInt(dlg, IDC_ED_OFFY, &ok, TRUE);
    if (ok) g_cfg.offset_y = oy;

    int clk_idx = (int)SendDlgItemMessageW(dlg, IDC_CB_LCLICK, CB_GETCURSEL, 0, 0);
    g_cfg.left_click = (clk_idx == 1) ? CLICK_COPY : (clk_idx == 2) ? CLICK_NONE : CLICK_CALENDAR;

    g_cfg.hide_fullscreen = get_chk_state(dlg, IDC_CHK_FULLSCR);
    g_cfg.tray_icon       = get_chk_state(dlg, IDC_CHK_TRAY);
    g_cfg.show_metrics    = get_chk_state(dlg, IDC_CHK_METRICS);
    g_cfg.auto_color_metrics = get_chk_state(dlg, IDC_CHK_AUTOCOLOR);
    int mpos_idx = (int)SendDlgItemMessageW(dlg, IDC_CB_MPOS, CB_GETCURSEL, 0, 0);
    g_cfg.metrics_pos = (mpos_idx == 1) ? METRICS_POS_LEFT : METRICS_POS_RIGHT;

    GetDlgItemTextW(dlg, IDC_ED_MLINE1, g_cfg.metrics_line1, 128);
    GetDlgItemTextW(dlg, IDC_ED_MLINE2, g_cfg.metrics_line2, 128);
    GetDlgItemTextW(dlg, IDC_ED_HWINFO, g_cfg.hwinfo_sensor, 128);

    BOOL autostart = get_chk_state(dlg, IDC_CHK_AUTOST);
    set_autostart_enabled(autostart);
}

static void draw_rounded_card(HDC hdc, const RECT *r, int rad, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, 1, border);
    HBRUSH old_b = (HBRUSH)SelectObject(hdc, br);
    HPEN old_p = (HPEN)SelectObject(hdc, pn);
    RoundRect(hdc, r->left, r->top, r->right, r->bottom, rad, rad);
    SelectObject(hdc, old_b);
    SelectObject(hdc, old_p);
    DeleteObject(br);
    DeleteObject(pn);
}

static void paint_settings_window(HWND hwnd, HDC hdc) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP old_bmp = (HBITMAP)SelectObject(mem, bmp);

    FillRect(mem, &rc, g_sui.br_bg);

    int rad = dpi_scale(8, g_sui.dpi);
    for (int i = 0; i < 4; i++) {
        draw_rounded_card(mem, &g_sui.cards[i], rad, g_sui.c_card, g_sui.c_border);
    }

    SetBkMode(mem, TRANSPARENT);
    HFONT old_f = (HFONT)SelectObject(mem, g_sui.font_bold);
    SetTextColor(mem, g_sui.c_text);

    static const wchar_t *titles[4] = {
        L"Živý náhľad",
        L"Formát a vzhľad",
        L"Pozícia a správanie",
        L"RAM a spotreba (W)"
    };
    int pad_l = dpi_scale(14, g_sui.dpi);
    int pad_t = dpi_scale(10, g_sui.dpi);
    for (int i = 0; i < 4; i++) {
        RECT tr = { g_sui.cards[i].left + pad_l, g_sui.cards[i].top + pad_t,
                    g_sui.cards[i].right - pad_l, g_sui.cards[i].top + dpi_scale(30, g_sui.dpi) };
        DrawTextW(mem, titles[i], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    /* Live taskbar clock preview inside Card 0 (dynamically sized to fit metrics + clock) */
    wchar_t f_l1[128] = {0}, f_l2[128] = {0}, f_m1[128] = {0}, f_m2[128] = {0};
    GetDlgItemTextW(hwnd, IDC_ED_LINE1, f_l1, 128);
    GetDlgItemTextW(hwnd, IDC_ED_LINE2, f_l2, 128);
    GetDlgItemTextW(hwnd, IDC_ED_MLINE1, f_m1, 128);
    GetDlgItemTextW(hwnd, IDC_ED_MLINE2, f_m2, 128);
    BOOL show_m = get_chk_state(hwnd, IDC_CHK_METRICS);
    BOOL auto_col = get_chk_state(hwnd, IDC_CHK_AUTOCOLOR);

    SYSTEMTIME st;
    GetLocalTime(&st);
    refresh_sys_metrics();

    wchar_t pl1[128], pl2[128], pm1[256], pm2[256];
    format_line(f_l1, &st, pl1, 128);
    format_line(f_l2, &st, pl2, 128);
    format_line_ex(f_m1, &st, pm1, 256, auto_col);
    format_line_ex(f_m2, &st, pm2, 256, auto_col);

    SelectObject(mem, g_sui.font_prev);
    SIZE s1 = {0}, s2 = {0};
    if (pl1[0]) GetTextExtentPoint32W(mem, pl1, (int)wcslen(pl1), &s1);
    if (pl2[0]) GetTextExtentPoint32W(mem, pl2, (int)wcslen(pl2), &s2);
    int clk_w = (s1.cx > s2.cx ? s1.cx : s2.cx) + dpi_scale(10, g_sui.dpi);

    int mw = 0;
    if (show_m) {
        int sm1_w = measure_rich_text(mem, g_sui.font_prev_m, g_sui.font_prev_m_bold, pm1);
        int sm2_w = measure_rich_text(mem, g_sui.font_prev_m, g_sui.font_prev_m_bold, pm2);
        mw = (sm1_w > sm2_w ? sm1_w : sm2_w) + dpi_scale(10, g_sui.dpi);
    }

    RECT pb = g_sui.preview_box;
    int need_w = clk_w + (show_m ? (mw + dpi_scale(12, g_sui.dpi)) : 0) + dpi_scale(16, g_sui.dpi);
    int min_pb_w = dpi_scale(110, g_sui.dpi);
    int max_pb_w = (g_sui.cards[0].right - g_sui.cards[0].left) - dpi_scale(175, g_sui.dpi);
    if (need_w < min_pb_w) need_w = min_pb_w;
    if (need_w > max_pb_w) need_w = max_pb_w;
    pb.left = pb.right - need_w;

    COLORREF tb_bg = g_light_theme ? RGB(218, 218, 218) : RGB(32, 32, 32);
    COLORREF tb_fg = g_light_theme ? RGB(20, 20, 20) : RGB(248, 248, 248);
    COLORREF tb_sub = g_light_theme ? RGB(42, 42, 42) : RGB(216, 216, 216);
    draw_rounded_card(mem, &pb, dpi_scale(6, g_sui.dpi), tb_bg, g_sui.c_border);

    int px_right = pb.right - dpi_scale(8, g_sui.dpi);
    int clk_l = px_right - clk_w;
    if (clk_l < pb.left + dpi_scale(6, g_sui.dpi)) clk_l = pb.left + dpi_scale(6, g_sui.dpi);
    int mid_y = (pb.top + pb.bottom) / 2;

    SelectObject(mem, g_sui.font_prev);
    SetTextColor(mem, tb_fg);
    RECT r1 = { clk_l, pb.top + dpi_scale(3, g_sui.dpi), px_right, mid_y + 1 };
    RECT r2 = { clk_l, mid_y - 1, px_right, pb.bottom - dpi_scale(3, g_sui.dpi) };
    DrawTextW(mem, pl1, -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    DrawTextW(mem, pl2, -1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    if (show_m) {
        int sep_x = clk_l - dpi_scale(4, g_sui.dpi);
        if (sep_x > pb.left + dpi_scale(24, g_sui.dpi)) {
            HPEN hsep = CreatePen(PS_SOLID, 1, g_light_theme ? RGB(180, 180, 180) : RGB(75, 75, 75));
            HPEN op = (HPEN)SelectObject(mem, hsep);
            MoveToEx(mem, sep_x, pb.top + dpi_scale(8, g_sui.dpi), NULL);
            LineTo(mem, sep_x, pb.bottom - dpi_scale(8, g_sui.dpi));
            SelectObject(mem, op);
            DeleteObject(hsep);

            int ml = sep_x - dpi_scale(4, g_sui.dpi) - mw;
            if (ml < pb.left + dpi_scale(6, g_sui.dpi)) ml = pb.left + dpi_scale(6, g_sui.dpi);
            RECT rm1 = { ml, pb.top + dpi_scale(3, g_sui.dpi), sep_x - dpi_scale(4, g_sui.dpi), mid_y + 1 };
            RECT rm2 = { ml, mid_y - 1, sep_x - dpi_scale(4, g_sui.dpi), pb.bottom - dpi_scale(3, g_sui.dpi) };
            draw_rich_text(mem, g_sui.font_prev_m, g_sui.font_prev_m_bold, tb_sub, g_light_theme, &rm1, pm1);
            draw_rich_text(mem, g_sui.font_prev_m, g_sui.font_prev_m_bold, tb_sub, g_light_theme, &rm2, pm2);
        }
    }

    /* Live telemetry readout on the left side of Card 0 */
    SelectObject(mem, g_sui.font_small);
    SetTextColor(mem, g_sui.c_muted);
    wchar_t tel1[128], tel2[128];
    swprintf(tel1, 128, L"RAM: %.1f / %.0f GB (%lu%%)", g_metrics.ram_used_gb, g_metrics.ram_total_gb, g_metrics.ram_pct);
    if (g_metrics.has_power) {
        swprintf(tel2, 128, L"Spotreba: %.1f W (%s)", g_metrics.power_w, g_metrics.power_source);
    } else {
        swprintf(tel2, 128, L"Spotreba: %s", g_metrics.power_source);
    }
    RECT rt1 = { g_sui.cards[0].left + pad_l, pb.top + dpi_scale(2, g_sui.dpi), pb.left - dpi_scale(10, g_sui.dpi), mid_y };
    RECT rt2 = { g_sui.cards[0].left + pad_l, mid_y, pb.left - dpi_scale(10, g_sui.dpi), pb.bottom - dpi_scale(2, g_sui.dpi) };
    DrawTextW(mem, tel1, -1, &rt1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    DrawTextW(mem, tel2, -1, &rt2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(mem, old_f);
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

static void draw_modern_button(const DRAWITEMSTRUCT *dis) {
    BOOL primary = (dis->CtlID == IDC_BTN_SAVE);
    BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
    BOOL focused = (dis->itemState & ODS_FOCUS) != 0;

    COLORREF fill, border, txt;
    if (primary) {
        fill = pressed ? adjust_color(g_sui.c_accent, g_sui.dark ? -22 : -18) : g_sui.c_accent;
        border = fill;
        txt = g_sui.c_accent_txt;
    } else {
        fill = pressed ? adjust_color(g_sui.c_card, g_sui.dark ? 16 : -14)
                       : (g_sui.dark ? RGB(48, 48, 48) : RGB(252, 252, 252));
        border = focused ? g_sui.c_accent : g_sui.c_border;
        txt = g_sui.c_text;
    }

    HBRUSH bg_br = CreateSolidBrush(g_sui.c_bg);
    FillRect(dis->hDC, &dis->rcItem, bg_br);
    DeleteObject(bg_br);

    int rad = dpi_scale(6, g_sui.dpi);
    draw_rounded_card(dis->hDC, &dis->rcItem, rad, fill, border);

    wchar_t label[64] = {0};
    GetWindowTextW(dis->hwndItem, label, 64);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, txt);
    HFONT old_f = (HFONT)SelectObject(dis->hDC, primary ? g_sui.font_bold : g_sui.font_body);
    RECT tr = dis->rcItem;
    DrawTextW(dis->hDC, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dis->hDC, old_f);
}

static void draw_modern_checkbox(const DRAWITEMSTRUCT *dis) {
    BOOL checked = (GetWindowLongPtrW(dis->hwndItem, GWLP_USERDATA) != 0);
    BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
    BOOL focused = (dis->itemState & ODS_FOCUS) != 0;

    HBRUSH bg_br = CreateSolidBrush(g_sui.c_card);
    FillRect(dis->hDC, &dis->rcItem, bg_br);
    DeleteObject(bg_br);

    int h = dis->rcItem.bottom - dis->rcItem.top;
    int box = dpi_scale(16, g_sui.dpi);
    int bx = dis->rcItem.left + dpi_scale(1, g_sui.dpi);
    int by = dis->rcItem.top + (h - box) / 2;
    RECT br = { bx, by, bx + box, by + box };

    COLORREF fill, border;
    if (checked) {
        fill = pressed ? adjust_color(g_sui.c_accent, g_sui.dark ? -20 : 18) : g_sui.c_accent;
        border = fill;
    } else {
        fill = pressed ? adjust_color(g_sui.c_edit_bg, g_sui.dark ? 14 : -12) : g_sui.c_edit_bg;
        border = focused ? g_sui.c_accent : (g_sui.dark ? RGB(138, 138, 138) : RGB(118, 118, 118));
    }

    draw_rounded_card(dis->hDC, &br, dpi_scale(4, g_sui.dpi), fill, border);

    if (checked) {
        int pen_w = dpi_scale(2, g_sui.dpi);
        if (pen_w < 2) pen_w = 2;
        HPEN chk_pen = CreatePen(PS_SOLID, pen_w, g_sui.c_accent_txt);
        HPEN old_p = (HPEN)SelectObject(dis->hDC, chk_pen);
        MoveToEx(dis->hDC, bx + box * 24 / 100, by + box * 52 / 100, NULL);
        LineTo(dis->hDC,   bx + box * 43 / 100, by + box * 72 / 100);
        LineTo(dis->hDC,   bx + box * 78 / 100, by + box * 30 / 100);
        SelectObject(dis->hDC, old_p);
        DeleteObject(chk_pen);
    }

    wchar_t label[128] = {0};
    GetWindowTextW(dis->hwndItem, label, 128);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, g_sui.c_text);
    HFONT old_f = (HFONT)SelectObject(dis->hDC, g_sui.font_body);
    RECT tr = dis->rcItem;
    tr.left = br.right + dpi_scale(8, g_sui.dpi);
    DrawTextW(dis->hDC, label, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dis->hDC, old_f);
}

static void destroy_settings_resources(void) {
    if (g_sui.font_body)   { DeleteObject(g_sui.font_body);   g_sui.font_body = NULL; }
    if (g_sui.font_bold)   { DeleteObject(g_sui.font_bold);   g_sui.font_bold = NULL; }
    if (g_sui.font_small)  { DeleteObject(g_sui.font_small);  g_sui.font_small = NULL; }
    if (g_sui.font_prev)   { DeleteObject(g_sui.font_prev);   g_sui.font_prev = NULL; }
    if (g_sui.font_prev_m) { DeleteObject(g_sui.font_prev_m); g_sui.font_prev_m = NULL; }
    if (g_sui.font_prev_m_bold) { DeleteObject(g_sui.font_prev_m_bold); g_sui.font_prev_m_bold = NULL; }
    if (g_sui.br_bg)       { DeleteObject(g_sui.br_bg);       g_sui.br_bg = NULL; }
    if (g_sui.br_card)     { DeleteObject(g_sui.br_card);     g_sui.br_card = NULL; }
    if (g_sui.br_edit)     { DeleteObject(g_sui.br_edit);     g_sui.br_edit = NULL; }
}

static LRESULT CALLBACK settings_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ZeroMemory(&g_sui, sizeof(g_sui));
            UINT dpi = GetDpiForWindow(hwnd);
            if (!dpi) dpi = 96;
            g_sui.dpi = dpi;
            g_sui.dark = !is_light_app_theme();

            /* Apply Windows 11 DWM dark titlebar + rounded corners */
            BOOL dark_attr = g_sui.dark;
            DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark_attr, sizeof(dark_attr));
            DWORD corner = DWMWCP_ROUND;
            DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));

            if (g_sui.dark) {
                g_sui.c_bg         = RGB(32, 32, 32);
                g_sui.c_card       = RGB(43, 43, 43);
                g_sui.c_border     = RGB(62, 62, 62);
                g_sui.c_edit_bg    = RGB(52, 52, 52);
                g_sui.c_text       = RGB(244, 244, 244);
                g_sui.c_muted      = RGB(176, 176, 176);
                g_sui.c_accent     = RGB(96, 205, 255);
                g_sui.c_accent_txt = RGB(12, 12, 12);
            } else {
                g_sui.c_bg         = RGB(243, 243, 243);
                g_sui.c_card       = RGB(255, 255, 255);
                g_sui.c_border     = RGB(224, 224, 224);
                g_sui.c_edit_bg    = RGB(252, 252, 252);
                g_sui.c_text       = RGB(24, 24, 24);
                g_sui.c_muted      = RGB(102, 102, 102);
                g_sui.c_accent     = RGB(0, 103, 192);
                g_sui.c_accent_txt = RGB(255, 255, 255);
            }
            g_sui.br_bg   = CreateSolidBrush(g_sui.c_bg);
            g_sui.br_card = CreateSolidBrush(g_sui.c_card);
            g_sui.br_edit = CreateSolidBrush(g_sui.c_edit_bg);

            g_sui.font_body = CreateFontW(-dpi_scale(14, dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Variable Text");
            g_sui.font_bold = CreateFontW(-dpi_scale(14, dpi), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Variable Text");
            g_sui.font_small = CreateFontW(-dpi_scale(12, dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Variable Text");
            g_sui.font_prev = CreateFontW(-dpi_scale(g_cfg.font_size, dpi), 0, 0, 0, g_cfg.font_weight, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, g_cfg.font_name);
            g_sui.font_prev_m = CreateFontW(-dpi_scale(g_cfg.font_size, dpi), 0, 0, 0, g_cfg.font_weight, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, g_cfg.font_name);
            g_sui.font_prev_m_bold = CreateFontW(-dpi_scale(g_cfg.font_size, dpi), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, g_cfg.font_name);

            int pad = dpi_scale(14, dpi);
            int card_w = dpi_scale(510, dpi);
            int in_l = pad + dpi_scale(14, dpi);
            int in_r = pad + card_w - dpi_scale(14, dpi);
            int col2_x = in_l + dpi_scale(194, dpi);
            int col2_w = in_r - col2_x;
            int rh = dpi_scale(30, dpi);
            int eh = dpi_scale(24, dpi);
            int gap = dpi_scale(10, dpi);
            int y = pad;

            #define ADD_LBL(txt, yy) do { \
                HWND h = CreateWindowW(L"STATIC", txt, WS_CHILD|WS_VISIBLE|SS_CENTERIMAGE, \
                    in_l, (yy), dpi_scale(186, dpi), eh, hwnd, NULL, g_hinst, NULL); \
                SendMessageW(h, WM_SETFONT, (WPARAM)g_sui.font_body, TRUE); \
            } while (0)

            #define ADD_EDIT(id, txt, xx, yy, ww) do { \
                HWND h = CreateWindowExW(0, L"EDIT", txt, \
                    WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL, \
                    (xx), (yy), (ww), eh, hwnd, (HMENU)(INT_PTR)(id), g_hinst, NULL); \
                SendMessageW(h, WM_SETFONT, (WPARAM)g_sui.font_body, TRUE); \
                SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN|EC_RIGHTMARGIN, MAKELPARAM(dpi_scale(6, dpi), dpi_scale(6, dpi))); \
            } while (0)

            #define ADD_CHK(id, txt, chk, xx, yy, ww) do { \
                HWND h = CreateWindowW(L"BUTTON", txt, \
                    WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW, \
                    (xx), (yy), (ww), dpi_scale(22, dpi), hwnd, (HMENU)(INT_PTR)(id), g_hinst, NULL); \
                SetWindowLongPtrW(h, GWLP_USERDATA, (chk) ? 1 : 0); \
            } while (0)

            /* Card 0: Live Preview */
            g_sui.cards[0].left   = pad;
            g_sui.cards[0].top    = y;
            g_sui.cards[0].right  = pad + card_w;
            g_sui.cards[0].bottom = y + dpi_scale(82, dpi);
            g_sui.preview_box.left   = in_r - dpi_scale(190, dpi);
            g_sui.preview_box.top    = y + dpi_scale(32, dpi);
            g_sui.preview_box.right  = in_r;
            g_sui.preview_box.bottom = g_sui.cards[0].bottom - dpi_scale(10, dpi);
            y = g_sui.cards[0].bottom + gap;

            /* Card 1: Format & Appearance */
            g_sui.cards[1].left  = pad;
            g_sui.cards[1].top   = y;
            g_sui.cards[1].right = pad + card_w;
            y += dpi_scale(34, dpi);

            ADD_LBL(L"1. riadok (čas):", y);
            ADD_EDIT(IDC_ED_LINE1, g_cfg.line1, col2_x, y, col2_w);
            y += rh;

            ADD_LBL(L"2. riadok (dátum):", y);
            ADD_EDIT(IDC_ED_LINE2, g_cfg.line2, col2_x, y, col2_w);
            y += rh;

            wchar_t num[32];
            ADD_LBL(L"Veľkosť písma (px):", y);
            swprintf(num, 32, L"%d", g_cfg.font_size);
            ADD_EDIT(IDC_ED_FONTSIZE, num, col2_x, y, dpi_scale(64, dpi));
            y += rh;

            ADD_LBL(L"Monitory:", y);
            HWND cb_mon = CreateWindowW(L"COMBOBOX", NULL,
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,
                col2_x, y, col2_w, dpi_scale(120, dpi), hwnd, (HMENU)(INT_PTR)IDC_CB_MONITORS, g_hinst, NULL);
            SendMessageW(cb_mon, WM_SETFONT, (WPARAM)g_sui.font_body, TRUE);
            if (g_sui.dark) SetWindowTheme(cb_mon, L"DarkMode_CFD", NULL);
            SendMessageW(cb_mon, CB_ADDSTRING, 0, (LPARAM)L"Všetky monitory");
            SendMessageW(cb_mon, CB_ADDSTRING, 0, (LPARAM)L"Len hlavný monitor");
            SendMessageW(cb_mon, CB_ADDSTRING, 0, (LPARAM)L"Len sekundárne monitory");
            SendMessageW(cb_mon, CB_SETCURSEL, (WPARAM)g_cfg.monitors, 0);
            y += rh;

            ADD_LBL(L"Ľavý klik:", y);
            HWND cb_clk = CreateWindowW(L"COMBOBOX", NULL,
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,
                col2_x, y, col2_w, dpi_scale(120, dpi), hwnd, (HMENU)(INT_PTR)IDC_CB_LCLICK, g_hinst, NULL);
            SendMessageW(cb_clk, WM_SETFONT, (WPARAM)g_sui.font_body, TRUE);
            if (g_sui.dark) SetWindowTheme(cb_clk, L"DarkMode_CFD", NULL);
            SendMessageW(cb_clk, CB_ADDSTRING, 0, (LPARAM)L"Windows Kalendár (Win+N)");
            SendMessageW(cb_clk, CB_ADDSTRING, 0, (LPARAM)L"Kopírovať čas a dátum");
            SendMessageW(cb_clk, CB_ADDSTRING, 0, (LPARAM)L"Nič");
            SendMessageW(cb_clk, CB_SETCURSEL, (WPARAM)g_cfg.left_click, 0);
            y += rh + dpi_scale(4, dpi);
            g_sui.cards[1].bottom = y;
            y += gap;

            /* Card 2: Position & Behavior */
            g_sui.cards[2].left  = pad;
            g_sui.cards[2].top   = y;
            g_sui.cards[2].right = pad + card_w;
            y += dpi_scale(34, dpi);

            ADD_LBL(L"Odsadenie (-1=auto, hl/sek):", y);
            swprintf(num, 32, L"%d", g_cfg.primary_right_offset);
            ADD_EDIT(IDC_ED_PROFF, num, col2_x, y, dpi_scale(64, dpi));
            swprintf(num, 32, L"%d", g_cfg.secondary_right_offset);
            ADD_EDIT(IDC_ED_SECOFF, num, col2_x + dpi_scale(74, dpi), y, dpi_scale(64, dpi));
            y += rh;

            ADD_LBL(L"Jemný posun X / Y (px):", y);
            swprintf(num, 32, L"%d", g_cfg.offset_x);
            ADD_EDIT(IDC_ED_OFFX, num, col2_x, y, dpi_scale(64, dpi));
            swprintf(num, 32, L"%d", g_cfg.offset_y);
            ADD_EDIT(IDC_ED_OFFY, num, col2_x + dpi_scale(74, dpi), y, dpi_scale(64, dpi));
            y += rh + dpi_scale(2, dpi);

            int half_w = (in_r - in_l) / 2;
            ADD_CHK(IDC_CHK_FULLSCR, L"Skryť pri fullscreen", g_cfg.hide_fullscreen, in_l, y, half_w);
            ADD_CHK(IDC_CHK_TRAY,    L"Ikona v systémovej lište", g_cfg.tray_icon, in_l + half_w, y, half_w);
            y += dpi_scale(26, dpi);
            ADD_CHK(IDC_CHK_AUTOST,  L"Spúšťať automaticky po štarte Windowsu", get_autostart_enabled(), in_l, y, in_r - in_l);
            y += dpi_scale(30, dpi);
            g_sui.cards[2].bottom = y;
            y += gap;

            /* Card 3: RAM & Power Metrics */
            g_sui.cards[3].left  = pad;
            g_sui.cards[3].top   = y;
            g_sui.cards[3].right = pad + card_w;
            y += dpi_scale(34, dpi);

            ADD_CHK(IDC_CHK_METRICS, L"Zobraziť RAM a spotrebu na taskbare", g_cfg.show_metrics, in_l, y, in_r - in_l);
            y += dpi_scale(26, dpi);
            ADD_CHK(IDC_CHK_AUTOCOLOR, L"Dynamické farby pri vysokej teplote / spotrebe / RAM", g_cfg.auto_color_metrics, in_l, y, in_r - in_l);
            y += dpi_scale(28, dpi);

            ADD_LBL(L"Pozícia metrík:", y);
            HWND cb_mpos = CreateWindowW(L"COMBOBOX", NULL,
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,
                col2_x, y, col2_w, dpi_scale(100, dpi), hwnd, (HMENU)(INT_PTR)IDC_CB_MPOS, g_hinst, NULL);
            SendMessageW(cb_mpos, WM_SETFONT, (WPARAM)g_sui.font_body, TRUE);
            if (g_sui.dark) SetWindowTheme(cb_mpos, L"DarkMode_CFD", NULL);
            SendMessageW(cb_mpos, CB_ADDSTRING, 0, (LPARAM)L"Vľavo od tray (vpravo)");
            SendMessageW(cb_mpos, CB_ADDSTRING, 0, (LPARAM)L"Ľavý okraj taskbaru");
            SendMessageW(cb_mpos, CB_SETCURSEL, (WPARAM)g_cfg.metrics_pos, 0);
            y += rh;

            ADD_LBL(L"Metriky 1. riadok:", y);
            ADD_EDIT(IDC_ED_MLINE1, g_cfg.metrics_line1, col2_x, y, col2_w);
            y += rh;

            ADD_LBL(L"Metriky 2. riadok:", y);
            ADD_EDIT(IDC_ED_MLINE2, g_cfg.metrics_line2, col2_x, y, col2_w);
            y += rh;

            ADD_LBL(L"HWiNFO senzor (vol.):", y);
            ADD_EDIT(IDC_ED_HWINFO, g_cfg.hwinfo_sensor, col2_x, y, col2_w);
            y += rh;

            HWND hst = CreateWindowW(L"STATIC",
                L"Bez jednotiek: {ram_used} {w} {temp} {rpm} {rpm_k} {hw_val:X} | S jedn.: {power} {cpu_temp} {fan}",
                WS_CHILD|WS_VISIBLE, in_l, y, in_r - in_l, dpi_scale(30, dpi),
                hwnd, (HMENU)(INT_PTR)IDC_LBL_STATUS, g_hinst, NULL);
            SendMessageW(hst, WM_SETFONT, (WPARAM)g_sui.font_small, TRUE);
            y += dpi_scale(34, dpi);
            g_sui.cards[3].bottom = y;
            y += dpi_scale(14, dpi);

            /* Bottom Action Bar (modern owner-draw rounded buttons) */
            int bw = dpi_scale(86, dpi), bh = dpi_scale(32, dpi);
            int bgap = dpi_scale(8, dpi);
            int bx_close = pad + card_w - bw;
            int bx_apply = bx_close - bgap - bw;
            int bx_save  = bx_apply - bgap - bw;

            CreateWindowW(L"BUTTON", L"? Pomocník",
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                pad, y, dpi_scale(92, dpi), bh, hwnd, (HMENU)(INT_PTR)IDC_BTN_HELP, g_hinst, NULL);
            CreateWindowW(L"BUTTON", L"Dokumentácia",
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                pad + dpi_scale(92, dpi) + bgap, y, dpi_scale(98, dpi), bh, hwnd, (HMENU)(INT_PTR)IDC_BTN_DOCS, g_hinst, NULL);

            CreateWindowW(L"BUTTON", L"Uložiť",
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW|BS_DEFPUSHBUTTON,
                bx_save, y, bw, bh, hwnd, (HMENU)(INT_PTR)IDC_BTN_SAVE, g_hinst, NULL);
            CreateWindowW(L"BUTTON", L"Použiť",
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                bx_apply, y, bw, bh, hwnd, (HMENU)(INT_PTR)IDC_BTN_APPLY, g_hinst, NULL);
            CreateWindowW(L"BUTTON", L"Zavrieť",
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                bx_close, y, bw, bh, hwnd, (HMENU)(INT_PTR)IDC_BTN_CLOSE, g_hinst, NULL);

            g_sui.client_w = card_w + pad * 2;
            g_sui.client_h = y + bh + pad;

            update_metrics_controls_enabled(hwnd);
            SetTimer(hwnd, TIMER_PREVIEW, 1000, NULL);

            #undef ADD_LBL
            #undef ADD_EDIT
            #undef ADD_CHK
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paint_settings_window(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lp;
            if (dis && dis->CtlType == ODT_BUTTON) {
                if (is_chk_id((int)dis->CtlID)) {
                    draw_modern_checkbox(dis);
                } else {
                    draw_modern_button(dis);
                }
                return TRUE;
            }
            break;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wp;
            HWND ctl = (HWND)lp;
            int id = GetDlgCtrlID(ctl);
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, g_sui.c_card);
            SetTextColor(hdc, (id == IDC_LBL_STATUS) ? g_sui.c_muted : g_sui.c_text);
            return (LRESULT)g_sui.br_card;
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, g_sui.c_edit_bg);
            SetTextColor(hdc, g_sui.c_text);
            return (LRESULT)g_sui.br_edit;
        }

        case WM_TIMER:
            if (wp == TIMER_PREVIEW) {
                InvalidateRect(hwnd, &g_sui.cards[0], FALSE);
                return 0;
            }
            break;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (is_chk_id(id) && code == BN_CLICKED) {
                HWND hchk = GetDlgItem(hwnd, id);
                if (hchk) {
                    LONG_PTR cur = GetWindowLongPtrW(hchk, GWLP_USERDATA);
                    SetWindowLongPtrW(hchk, GWLP_USERDATA, cur ? 0 : 1);
                    InvalidateRect(hchk, NULL, FALSE);
                }
                if (id == IDC_CHK_METRICS) {
                    update_metrics_controls_enabled(hwnd);
                    InvalidateRect(hwnd, &g_sui.cards[0], FALSE);
                } else if (id == IDC_CHK_AUTOCOLOR) {
                    InvalidateRect(hwnd, &g_sui.cards[0], FALSE);
                }
                return 0;
            }
            if (code == EN_CHANGE && (id == IDC_ED_LINE1 || id == IDC_ED_LINE2 ||
                                      id == IDC_ED_MLINE1 || id == IDC_ED_MLINE2)) {
                InvalidateRect(hwnd, &g_sui.cards[0], FALSE);
                return 0;
            }
            if (id == IDC_BTN_APPLY || id == IDC_BTN_SAVE) {
                read_settings_from_ui(hwnd);
                save_config();
                sync_tray_icon();
                g_last_metrics_ms = 0;
                rebuild_clocks();
                if (id == IDC_BTN_SAVE) {
                    DestroyWindow(hwnd);
                } else {
                    SetDlgItemTextW(hwnd, IDC_LBL_STATUS, L"Uložené a aplikované.");
                    InvalidateRect(hwnd, &g_sui.cards[0], FALSE);
                }
                return 0;
            }
            if (id == IDC_BTN_HELP) {
                show_help_dialog(hwnd);
                return 0;
            }
            if (id == IDC_BTN_DOCS) {
                ShellExecuteW(NULL, L"open",
                    L"https://github.com/pato7/clock-pato#configuration-clock-patoini",
                    NULL, NULL, SW_SHOWNORMAL);
                return 0;
            }
            if (id == IDC_BTN_CLOSE || id == IDCANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_PREVIEW);
            destroy_settings_resources();
            g_settings_hwnd = NULL;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void open_settings_dialog(void) {
    if (g_settings_hwnd && IsWindow(g_settings_hwnd)) {
        SetForegroundWindow(g_settings_hwnd);
        return;
    }

    POINT pt;
    GetCursorPos(&pt);
    HMONITOR hmon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { .cbSize = sizeof(mi) };
    GetMonitorInfoW(hmon, &mi);

    wchar_t title[64];
    swprintf(title, 64, L"clock-pato %s — Nastavenia", APP_VERSION);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    DWORD exstyle = WS_EX_APPWINDOW;

    g_settings_hwnd = CreateWindowExW(
        exstyle,
        L"ClockPatoSettings",
        title,
        style,
        CW_USEDEFAULT, CW_USEDEFAULT, 520, 620,
        NULL, NULL, g_hinst, NULL);
    if (g_settings_hwnd) {
        /* Exact DPI-aware client-to-window size so buttons are never clipped */
        RECT wr = { 0, 0, g_sui.client_w, g_sui.client_h };
        AdjustWindowRectExForDpi(&wr, style, FALSE, exstyle, g_sui.dpi ? g_sui.dpi : 96);
        int win_w = wr.right - wr.left;
        int win_h = wr.bottom - wr.top;
        int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - win_w) / 2;
        int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - win_h) / 2;
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y < mi.rcWork.top)  y = mi.rcWork.top;

        SetWindowPos(g_settings_hwnd, NULL, x, y, win_w, win_h, SWP_NOZORDER);
        SendMessageW(g_settings_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)g_app_icon);
        SendMessageW(g_settings_hwnd, WM_SETICON, ICON_BIG, (LPARAM)g_app_icon);
        ShowWindow(g_settings_hwnd, SW_SHOW);
        SetForegroundWindow(g_settings_hwnd);
    }
}

/* -------------------------------------------------------------------------
 * Hidden Host Window Procedure (Timers, Tray, Explorer Restart, Theme)
 * ------------------------------------------------------------------------- */

static LRESULT CALLBACK host_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_msg_taskbar_created && g_msg_taskbar_created != 0) {
        g_tray_added = FALSE;
        sync_tray_icon();
        rebuild_clocks();
        return 0;
    }

    switch (msg) {
        case WM_TIMER:
            if (wp == TIMER_TICK) {
                update_all_clocks(FALSE);
                schedule_next_second_tick();
            } else if (wp == TIMER_LAYOUT) {
                /* Periodic check for fullscreen / taskbar / theme changes */
                BOOL light = is_light_taskbar_theme();
                if (light != g_light_theme) {
                    g_light_theme = light;
                    g_last_bg_sample = 0;
                }
                update_all_clocks(FALSE);
            } else if (wp == TIMER_UPDATE) {
                KillTimer(hwnd, TIMER_UPDATE);
                if (g_cfg.check_updates) start_update_check(FALSE);
            }
            return 0;

        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
        case WM_DISPLAYCHANGE:
            g_light_theme = is_light_taskbar_theme();
            g_last_bg_sample = 0;
            rebuild_clocks();
            return 0;

        case WM_TRAYICON:
            if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) {
                POINT pt;
                GetCursorPos(&pt);
                show_context_menu(hwnd, pt);
            } else if (LOWORD(lp) == WM_LBUTTONDBLCLK) {
                open_settings_dialog();
            }
            return 0;

        case WM_SHOW_SETTINGS:
            update_all_clocks(TRUE);
            open_settings_dialog();
            return 0;

        case WM_UPDATE_RESULT: {
            UpdateCheckResult *res = (UpdateCheckResult *)lp;
            if (!res) return 0;
            if (res->has_update) {
                if (!res->manual) {
                    wchar_t bmsg[256];
                    swprintf(bmsg, 256,
                        L"Dostupná nová verzia %s (máš %s).\nKlikni pravým na hodiny → Skontrolovať aktualizácie.",
                        res->latest_tag, APP_VERSION);
                    show_tray_balloon(L"clock-pato — nová verzia", bmsg);
                } else {
                    wchar_t q[512];
                    swprintf(q, 512,
                        L"Je dostupná nová verzia clock-pato %s (aktuálna: %s).\n\n"
                        L"Chceš ju teraz stiahnuť, nahradiť aktuálny .exe súbor a reštartovať aplikáciu?",
                        res->latest_tag, APP_VERSION);
                    if (MessageBoxW(hwnd, q, L"clock-pato — Aktualizácia", MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND) == IDYES) {
                        if (!perform_self_update(res)) {
                            MessageBoxW(hwnd,
                                L"Nepodarilo sa stiahnuť alebo nahradiť súbor. Skontroluj pripojenie alebo stiahni novú verziu ručne z GitHub Releases.",
                                L"clock-pato — Chyba aktualizácie", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
                        }
                    }
                }
            } else if (res->manual) {
                if (res->http_status == 200) {
                    wchar_t okm[256];
                    swprintf(okm, 256, L"Používaš najnovšiu verziu clock-pato (%s).", APP_VERSION);
                    MessageBoxW(hwnd, okm, L"clock-pato — Aktualizácie", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
                } else if (res->http_status == 404 || res->http_status == 401 || res->http_status == 403) {
                    MessageBoxW(hwnd,
                        L"Nepodarilo sa načítať GitHub Releases (HTTP 404/401).\n\n"
                        L"Ak je repozitár pato7/clock-pato súkromný (private), pridaj do clock-pato.ini riadok:\n"
                        L"github_token=ghp_...\n"
                        L"(alebo prepni repozitár na public).",
                        L"clock-pato — Aktualizácie", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
                } else {
                    wchar_t errm[256];
                    swprintf(errm, 256, L"Kontrola aktualizácií zlyhala (HTTP %lu). Skontroluj internetové pripojenie.", res->http_status);
                    MessageBoxW(hwnd, errm, L"clock-pato — Aktualizácie", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
                }
            }
            free(res);
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_TICK);
            KillTimer(hwnd, TIMER_LAYOUT);
            KillTimer(hwnd, TIMER_UPDATE);
            if (g_tray_added) {
                NOTIFYICONDATAW nid = { .cbSize = sizeof(nid), .hWnd = hwnd, .uID = 1 };
                Shell_NotifyIconW(NIM_DELETE, &nid);
                g_tray_added = FALSE;
            }
            destroy_all_clocks();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* -------------------------------------------------------------------------
 * Entry Point
 * ------------------------------------------------------------------------- */

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE hprev, LPWSTR cmdline, int show) {
    (void)hprev; (void)show;
    g_hinst = hinst;

    BOOL is_updated_relaunch = (cmdline && wcsstr(cmdline, L"--updated") != NULL);
    HANDLE hMutex = NULL;
    for (int attempt = 0; attempt < (is_updated_relaunch ? 15 : 1); attempt++) {
        hMutex = CreateMutexW(NULL, TRUE, L"Local\\clock-pato-singleton");
        if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(hMutex);
            hMutex = NULL;
            if (is_updated_relaunch) {
                Sleep(200);
                continue;
            }
            HWND existing = FindWindowW(L"ClockPatoHost", NULL);
            if (existing) PostMessageW(existing, WM_SHOW_SETTINGS, 0, 0);
            return 0;
        }
        break;
    }
    if (!hMutex) return 0;

    cleanup_old_update_binary();

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    HRESULT hr_com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(hr_com)) {
        CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER,
            &IID_IUIAutomation, (void **)&g_uia);
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    init_ini_path();
    load_config();

    g_app_icon = LoadIconW(hinst, MAKEINTRESOURCEW(IDI_APPICON));
    if (!g_app_icon) g_app_icon = LoadIconW(NULL, IDI_APPLICATION);
    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hinst;
    wc.lpfnWndProc = host_wndproc;
    wc.lpszClassName = L"ClockPatoHost";
    RegisterClassExW(&wc);

    WNDCLASSEXW wco = {0};
    wco.cbSize = sizeof(wco);
    wco.hInstance = hinst;
    wco.lpfnWndProc = clock_wndproc;
    wco.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wco.lpszClassName = L"ClockPatoOverlay";
    RegisterClassExW(&wco);

    WNDCLASSEXW wcs = {0};
    wcs.cbSize = sizeof(wcs);
    wcs.hInstance = hinst;
    wcs.lpfnWndProc = settings_wndproc;
    wcs.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wcs.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wcs.lpszClassName = L"ClockPatoSettings";
    RegisterClassExW(&wcs);

    g_host_hwnd = CreateWindowExW(0, L"ClockPatoHost", L"clock-pato", 0,
        0, 0, 0, 0, NULL, NULL, hinst, NULL);
    if (!g_host_hwnd) {
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    sync_tray_icon();
    rebuild_clocks();
    schedule_next_second_tick();
    SetTimer(g_host_hwnd, TIMER_LAYOUT, 250, NULL);
    if (g_cfg.check_updates) SetTimer(g_host_hwnd, TIMER_UPDATE, 15000, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (g_settings_hwnd && IsDialogMessageW(g_settings_hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_pdh_query) { PdhCloseQuery(g_pdh_query); g_pdh_query = NULL; }
    if (g_uia) { IUIAutomation_Release(g_uia); g_uia = NULL; }
    if (SUCCEEDED(hr_com)) CoUninitialize();
    if (hMutex) CloseHandle(hMutex);
    return 0;
}
