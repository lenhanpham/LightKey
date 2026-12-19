// LightKey for Windows: tray icon (V / E), menu, and the message loop the hooks need.
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <ctime>
#include <cmath>
#include <algorithm>
#include <windowsx.h>
#include "Core.h"
#include "Prefs.h"
#include "Site.h"
#include "Settings.h"
#include "Updater.h"
#include "Emoji.h"
#include "CrashReporter.h"
#include "../../Engine/Vietnamese.h"
#include "resource.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")

static const UINT WM_TRAY = WM_APP + 1;
static const UINT WM_LIGHTKEY_SETLANG = WM_APP + 2;   // tests: wParam = language (0 English, 1 Vietnamese)
static const UINT WM_LIGHTKEY_EMOJI = WM_APP + 5;     // the emoji hotkey, posted from the keyboard hook
static const UINT WM_LIGHTKEY_RELOAD = WM_APP + 7;    // tests: a setting changed in the registry (WM_APP + 6 is site::WM_SITE)
static const UINT WM_TASKBARCREATED = RegisterWindowMessageW(L"TaskbarCreated");   // Explorer (re)started: the tray is empty
static const UINT TIMER_FLUSH = 1;
static const UINT TIMER_TRIM = 2;
static const UINT TIMER_UPDATE_STARTUP = 3;
static const UINT TIMER_UPDATE_HOURLY = 4;
static const UINT TIMER_TRAY_CLICK = 5;
static bool _trayClickPending = false;
static bool _ignoreNextTrayLButtonUp = false;
enum { UI_SETTINGS = 1, UI_FIRSTRUN = 2, UI_ABOUT = 3, UI_GUIDE = 4, UI_LOG = 5, UI_EMOJI = 6 };
enum { ID_VIET = 100, ID_ENG, ID_SETTINGS, ID_AUTOSWITCH, ID_UPDATE, ID_LOGTOGGLE, ID_LOG, ID_ABOUT, ID_QUIT, ID_FEEDBACK, ID_GUIDE, ID_AUTOSWITCH_APP };

static void trimWorkingSet() {
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

static void launchChildArgs(const wchar_t* args) {
    wchar_t exe[MAX_PATH] = {0};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return;
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" " + args;
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(exe, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

/// Runs update checks in a short-lived child process so WinHTTP/TLS DLLs are never loaded into LightKeyTray.
static void launchUpdater(bool manual) {
    launchChildArgs(manual ? L"--update-manual" : L"--update-check");
}

static void checkDailyUpdateDue() {
    if (!lightkey::prefs::getInt(L"AutoUpdate", 1)) return;
    int last = lightkey::prefs::getInt(L"LastUpdateCheck", 0);
    if (time(nullptr) - last >= 24 * 3600) launchUpdater(false);
}

static const wchar_t* uiModeArg(int mode) {
    switch (mode) {
    case UI_FIRSTRUN: return L"firstrun";
    case UI_ABOUT:    return L"about";
    case UI_GUIDE:    return L"guide";
    case UI_LOG:      return L"log";
    case UI_EMOJI:    return L"emoji";
    default:          return L"settings";
    }
}

/// Launches (or messages) the out-of-process --ui helper so the resident tray/hook process never loads
/// GDI+, Direct2D, DirectWrite, ComCtl32, or Emoji.json into its Working Set.
static void launchUiHelper(int mode) {
    if (HWND helper = FindWindowW(L"LightKeyUIHelper", nullptr)) {
        DWORD pid = 0; GetWindowThreadProcessId(helper, &pid);
        if (mode != UI_EMOJI) AllowSetForegroundWindow(pid);
        PostMessageW(helper, lightkey::core::WM_LIGHTKEY_UI_SHOW, (WPARAM)mode, 0);
        return;
    }
    wchar_t exe[MAX_PATH] = {0};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return;
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --ui " + uiModeArg(mode);
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(exe, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static void showUiMode(HINSTANCE inst, int mode) {
    using namespace lightkey;
    switch (mode) {
    case UI_SETTINGS: ui::showSettings(inst, false); break;
    case UI_FIRSTRUN: ui::showSettings(inst, true); break;
    case UI_ABOUT:    ui::showAbout(inst); break;
    case UI_GUIDE:    ui::showOnboarding(inst); break;
    case UI_LOG:      ui::showTypingLog(inst); break;
    case UI_EMOJI:    emoji::toggle(); break;
    }
}

static HINSTANCE _uiInst = nullptr;
static LRESULT CALLBACK uiHelperProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    using namespace lightkey;
    switch (msg) {
    case core::WM_LIGHTKEY_UI_SHOW:
        showUiMode(_uiInst, (int)wp);
        return 0;
    case core::WM_LIGHTKEY_LANG_CHANGED:
        ui::languageChanged((int)wp);
        emoji::languageChanged((int)wp);
        return 0;
    case WM_TIMER:
        if (wp == 1 && !ui::hasOpenWindows() && !emoji::isOpen()) DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static int runUiHelper(HINSTANCE inst, int mode) {
    _uiInst = inst;
    lightkey::core::setUiHelperMode(true);
    lightkey::emoji::install(inst);
    WNDCLASSW wc = {}; wc.lpfnWndProc = uiHelperProc; wc.hInstance = inst; wc.lpszClassName = L"LightKeyUIHelper";
    RegisterClassW(&wc);
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, L"LightKeyUIHelper", L"", 0, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    showUiMode(inst, mode);
    SetTimer(h, 1, 300, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}

static HWND _hwnd; static NOTIFYICONDATAW _nid = {};
static HICON _iconV, _iconE;

/// Tray glyph: outlined block E or V (no border), like E.jpeg / V.jpeg.
/// Both letters share one cap height, top line and stroke so switching E <-> V looks like one font;
/// each keeps its natural width (E 13:17, V 1.027:1).
struct PtF { float x, y; };
using Contour = std::vector<PtF>;
struct GlyphMetrics { int H, top; float stroke; };
static GlyphMetrics glyphMetrics(int S) {
    int H = (int)(S / 1.0272f);   // the wider letter (V, 1.027:1) must fit the icon width
    return { H, (S - H) / 2, (std::max)(1.f, roundf(0.062f * H)) };
}
// even-odd point-in-polygon over all contours
static bool insideEvenOdd(float px, float py, const std::vector<Contour>& cs) {
    bool in = false;
    for (const Contour& c : cs)
        for (size_t i = 0, n = c.size(); i < n; i++) {
            const PtF& a = c[i]; const PtF& b = c[(i + 1) % n];
            if ((a.y > py) != (b.y > py) && px < a.x + (py - a.y) * (b.x - a.x) / (b.y - a.y)) in = !in;
        }
    return in;
}
// inward miter offset of a clockwise (y-down) polygon by d pixels
static Contour insetContour(const Contour& p, float d) {
    Contour r; size_t n = p.size(); r.reserve(n);
    auto nrm = [](PtF a, PtF b) { float dx = b.x - a.x, dy = b.y - a.y, L = sqrtf(dx * dx + dy * dy); return PtF{-dy / L, dx / L}; };
    for (size_t k = 0; k < n; k++) {
        PtF p0 = p[(k + n - 1) % n], p1 = p[k], p2 = p[(k + 1) % n];
        PtF n1 = nrm(p0, p1), n2 = nrm(p1, p2);
        float m = d / (1.f + n1.x * n2.x + n1.y * n2.y);
        r.push_back({p1.x + (n1.x + n2.x) * m, p1.y + (n1.y + n2.y) * m});
    }
    return r;
}
static std::vector<Contour> glyphE(int S) {
    GlyphMetrics g = glyphMetrics(S);
    float u = g.H / 17.f; int w = (int)lroundf(13 * u), ox = (S - w) / 2;   // 13 x 17 stroke-unit grid, centred
    auto X = [&](int k) { return (float)(ox + (k == 13 ? w : (int)lroundf(k * u))); };
    auto Y = [&](int k) { return (float)(g.top + (k == 17 ? g.H : (int)lroundf(k * u))); };
    Contour o = {{X(0), Y(0)}, {X(13), Y(0)}, {X(13), Y(4)}, {X(5), Y(4)}, {X(5), Y(6)}, {X(11), Y(6)},
                 {X(11), Y(10)}, {X(5), Y(10)}, {X(5), Y(13)}, {X(13), Y(13)}, {X(13), Y(17)}, {X(0), Y(17)}};
    return {o, insetContour(o, g.stroke)};   // all edges horizontal/vertical: the inset stays pixel-aligned
}
static std::vector<Contour> glyphV(int S) {
    GlyphMetrics g = glyphMetrics(S);
    static const PtF k[] = {{-0.5136f, 0}, {-0.1766f, 0}, {0, 0.5467f}, {0.1766f, 0}, {0.5136f, 0}, {0.1528f, 1}, {-0.1528f, 1}};
    Contour o;
    for (PtF p : k) o.push_back({S / 2.f + p.x * g.H, g.top + p.y * g.H});
    return {o, insetContour(o, g.stroke)};
}
/// Even-odd fill of outer+inner contours, 8x8 supersampled coverage -> premultiplied ARGB.
static HICON makeIcon(wchar_t letter, bool dark, UINT dpi = 96) {
    int S = GetSystemMetricsForDpi(SM_CXSMICON, dpi);
    if (S < 16) S = 16;
    std::vector<Contour> g = (letter == L'E') ? glyphE(S) : glyphV(S);
    BITMAPINFO bo = {}; bo.bmiHeader.biSize = sizeof(bo.bmiHeader);
    bo.bmiHeader.biWidth = S; bo.bmiHeader.biHeight = -S;
    bo.bmiHeader.biPlanes = 1; bo.bmiHeader.biBitCount = 32;
    void* outBits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bo, DIB_RGB_COLORS, &outBits, nullptr, 0);
    HICON h = nullptr;
    if (color && outBits) {
        const int N = 8; DWORD* dst = (DWORD*)outBits;
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            int hits = 0;
            for (int j = 0; j < N; j++) for (int i = 0; i < N; i++)
                hits += insideEvenOdd(x + (i + 0.5f) / N, y + (j + 0.5f) / N, g);
            DWORD a = (DWORD)((hits * 255 + N * N / 2) / (N * N));
            DWORD c = dark ? a : 0;
            dst[y * S + x] = (a << 24) | (c << 16) | (c << 8) | c;
        }
        int stride = ((S + 15) / 16) * 2;
        std::vector<BYTE> zeros((size_t)stride * S, 0);
        HBITMAP mask = CreateBitmap(S, S, 1, 1, zeros.data());
        ICONINFO ii = {TRUE, 0, 0, mask, color};
        h = CreateIconIndirect(&ii);
        if (mask) DeleteObject(mask);
    }
    if (color) DeleteObject(color);
    return h;
}
static bool darkTaskbar() {
    HKEY h; DWORD v = 1, s = sizeof(v);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &h) == ERROR_SUCCESS) { RegQueryValueExW(h, L"SystemUsesLightTheme", nullptr, nullptr, (LPBYTE)&v, &s); RegCloseKey(h); }
    return v == 0;
}
static void updateTray(int lang) {
    _nid.hIcon = lang ? _iconV : _iconE;
    wcscpy_s(_nid.szTip, lang ? L"LightKey – Tiếng Việt" : L"LightKey – English");
    Shell_NotifyIconW(NIM_MODIFY, &_nid);
}
static void toggle(const wchar_t* key, int fallback) { lightkey::prefs::setInt(key, !lightkey::prefs::getInt(key, fallback)); lightkey::core::reloadSettings(); }
static std::wstring hotkeyLabel() {
    int hk = lightkey::prefs::getInt(L"SwitchKeyStatus", 0); if (!hk) hk = 0x7A000206;
    std::wstring t; if (hk & 0x100) t += L"Ctrl+"; if (hk & 0x200) t += L"Alt+"; if (hk & 0x800) t += L"Shift+"; if (hk & 0x400) t += L"Win+";
    int k = hk & 0xFF; if (k != 0xFE) { unsigned short ch = keyCodeToCharacter((unsigned int)(k | 0x10000)); if (k == 49) t += L"Space"; else if (ch) t += (wchar_t)ch; } else if (!t.empty()) t.pop_back();
    return t;
}
static void showMenu() {
    using namespace lightkey;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (core::language() ? MF_CHECKED : 0), ID_VIET, (L"Tiếng Việt\t" + hotkeyLabel()).c_str());
    AppendMenuW(m, MF_STRING | (prefs::getInt(L"AutoSwitchByTyping", 1) ? MF_CHECKED : 0), ID_AUTOSWITCH, L"Tự chuyển Anh/Việt");
    // per app: remembered for the app in front (the one before the tray click)
    std::wstring app; for (wchar_t c : core::frontAppDisplayName()) { app += c; if (c == L'&') app += L'&'; }   // && shows one &
    if (core::frontAppExcluded()) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, (app + L": đã loại trừ").c_str());
    else AppendMenuW(m, MF_STRING | (core::autoSwitchForFrontApp() ? MF_CHECKED : 0), ID_AUTOSWITCH_APP, (L"Tự chuyển ở " + app).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_SETTINGS, L"Mở LightKey…");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_GUIDE, L"Hướng dẫn…");
    AppendMenuW(m, MF_STRING, ID_FEEDBACK, L"Gửi góp ý…");
    AppendMenuW(m, MF_STRING, ID_UPDATE, L"Kiểm tra cập nhật…");
    AppendMenuW(m, MF_STRING, ID_ABOUT, L"Giới thiệu LightKey");
    HMENU dbg = CreatePopupMenu();
    AppendMenuW(dbg, MF_STRING | (prefs::getInt(L"TypingLogEnabled", 0) ? MF_CHECKED : 0), ID_LOGTOGGLE, L"Ghi nhật ký gõ");
    AppendMenuW(dbg, MF_STRING | (prefs::getInt(L"TypingLogEnabled", 0) ? 0 : MF_GRAYED), ID_LOG, L"Xem nhật ký gõ…");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)dbg, L"Gỡ lỗi");
    AppendMenuW(m, MF_STRING, ID_QUIT, L"Thoát LightKey");
    POINT pt; GetCursorPos(&pt); SetForegroundWindow(_hwnd);
    TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, _hwnd, nullptr);
    PostMessageW(_hwnd, WM_NULL, 0, 0);   // or the next menu vanishes at once (TrackPopupMenu remarks)
    DestroyMenu(m);
}
static LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    using namespace lightkey;
    if (WM_TASKBARCREATED && msg == WM_TASKBARCREATED) { Shell_NotifyIconW(NIM_ADD, &_nid); return 0; }   // put the icon back (_nid has the current one)
    switch (msg) {
    case WM_TRAY:
        if (LOWORD(lp) == WM_LBUTTONUP) {
            if (_ignoreNextTrayLButtonUp) {
                _ignoreNextTrayLButtonUp = false;
            } else {
                if (_trayClickPending) {
                    KillTimer(h, TIMER_TRAY_CLICK);
                    _trayClickPending = false;
                    core::setLanguageByUser(!core::language());   // complete earlier independent click before scheduling the next
                }
                if (SetTimer(h, TIMER_TRAY_CLICK, GetDoubleClickTime(), nullptr)) _trayClickPending = true;   // wait to distinguish single-click from double-click
                else core::setLanguageByUser(!core::language());
            }
        } else if (LOWORD(lp) == WM_LBUTTONDBLCLK) {
            KillTimer(h, TIMER_TRAY_CLICK);
            _trayClickPending = false;
            _ignoreNextTrayLButtonUp = true;   // swallow the trailing WM_LBUTTONUP of the double-click
            launchUiHelper(UI_SETTINGS);
        } else if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) {
            KillTimer(h, TIMER_TRAY_CLICK);
            _trayClickPending = false;
            showMenu();
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_VIET: core::setLanguageByUser(!core::language()); break;
        case ID_AUTOSWITCH: toggle(L"AutoSwitchByTyping", 1); break;
        case ID_AUTOSWITCH_APP: core::setAutoSwitchForFrontApp(!core::autoSwitchForFrontApp()); break;
        case ID_SETTINGS: launchUiHelper(UI_SETTINGS); break;
        case ID_UPDATE: launchUpdater(true); break;
        case ID_ABOUT: launchUiHelper(UI_ABOUT); break;
        case ID_FEEDBACK: ShellExecuteW(nullptr, L"open", L"https://lightkey.app/feedback?platform=windows&v=" LIGHTKEY_VERSION_W, nullptr, nullptr, SW_SHOWNORMAL); break;
        case ID_GUIDE: launchUiHelper(UI_GUIDE); break;
        case ID_LOGTOGGLE: toggle(L"TypingLogEnabled", 0); break;
        case ID_LOG: launchUiHelper(UI_LOG); break;
        case ID_QUIT: updater::installPendingAndQuit(); DestroyWindow(h); break;
        }
        return 0;
    case WM_APP + 3: launchUiHelper(UI_SETTINGS); return 0;
    case updater::WM_UPDATER: updater::onEvent(wp); return 0;
    case WM_LIGHTKEY_SETLANG: core::setLanguageQuiet((int)wp); return 1;
    case WM_LIGHTKEY_RELOAD: core::reloadSettings(); return 1;
    case core::WM_LIGHTKEY_GETLANG: return core::language();
    case core::WM_LIGHTKEY_SETLANG_USER: core::setLanguageByUser((int)wp); return 0;
    case core::WM_LIGHTKEY_RESET_TYPING: core::resetTyping(); return 0;
    case core::WM_LIGHTKEY_FLUSH_LOG: core::flushTypingLog(); return 0;
    case core::WM_LIGHTKEY_CLEAR_LOG: core::clearTypingLog(); return 0;
    case core::WM_LIGHTKEY_EMOJI_STATE: core::setEmojiPickerOpen(wp != 0, (HWND)lp); return 0;
    case WM_COPYDATA: {
        const COPYDATASTRUCT* cds = (const COPYDATASTRUCT*)lp;
        static const DWORD kMaxCopyDataBytes = 256 * sizeof(wchar_t);   // emoji / short text insertion only
        if (cds && cds->dwData == core::COPYDATA_INSERT_TEXT && cds->lpData &&
            cds->cbData > 0 && cds->cbData <= kMaxCopyDataBytes && (cds->cbData % sizeof(wchar_t)) == 0) {
            std::wstring text((const wchar_t*)cds->lpData, cds->cbData / sizeof(wchar_t));
            core::insertText(text);
            return 1;
        }
        return 0;
    }
    case WM_LIGHTKEY_EMOJI: if (!core::excludedAppInFront() || FindWindowW(L"LightKeyEmoji", nullptr)) launchUiHelper(UI_EMOJI); return 0;
    case WM_TIMER:
        if (wp == TIMER_FLUSH) core::flushTypingLog();
        else if (wp == TIMER_TRIM) { KillTimer(h, TIMER_TRIM); trimWorkingSet(); }
        else if (wp == TIMER_UPDATE_STARTUP) { KillTimer(h, TIMER_UPDATE_STARTUP); checkDailyUpdateDue(); }
        else if (wp == TIMER_UPDATE_HOURLY) checkDailyUpdateDue();
        else if (wp == TIMER_TRAY_CLICK) {
            KillTimer(h, TIMER_TRAY_CLICK);
            if (_trayClickPending) { _trayClickPending = false; core::setLanguageByUser(!core::language()); }
        }
        return 0;
    case site::WM_SITE: { HWND w; std::wstring host = site::lastHost(&w); if (w == GetForegroundWindow()) core::onSiteChanged(host); return 0; }
    case WM_SETTINGCHANGE: {
        if (!lp || wcscmp((LPCWSTR)lp, L"ImmersiveColorSet") != 0) return 0;   // a theme change: every other setting broadcast is ignored
        bool dark = darkTaskbar(); UINT dpi = GetDpiForWindow(h);
        if (_iconV) DestroyIcon(_iconV); if (_iconE) DestroyIcon(_iconE);
        _iconV = makeIcon(L'V', dark, dpi); _iconE = makeIcon(L'E', dark, dpi);
        updateTray(core::language()); return 0; }
    case WM_DPICHANGED: {
        bool dark = darkTaskbar(); UINT dpi = HIWORD(wp) ? HIWORD(wp) : GetDpiForWindow(h);
        if (_iconV) DestroyIcon(_iconV); if (_iconE) DestroyIcon(_iconE);
        _iconV = makeIcon(L'V', dark, dpi); _iconE = makeIcon(L'E', dark, dpi);
        updateTray(core::language()); return 0; }
    case WM_DESTROY: core::stop(); Shell_NotifyIconW(NIM_DELETE, &_nid); if (_iconV) DestroyIcon(_iconV); if (_iconE) DestroyIcon(_iconE); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
    lightkey::crash::install();           // a crash leaves a text report (no typed text) for the next launch
    lightkey::crash::selfTestIfAsked();   // hidden: --crash-self-test
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Out-of-process updater child (--update-check / --update-manual): keeps WinHTTP/TLS out of LightKeyTray
    if (cmdLine && wcsstr(cmdLine, L"--update-manual")) return lightkey::updater::runOutOfProcess(true);
    if (cmdLine && wcsstr(cmdLine, L"--update-check")) return lightkey::updater::runOutOfProcess(false);
    // Out-of-process UI helper mode (--ui <mode>): runs only the requested UI window(s) and exits on close
    if (cmdLine && wcsstr(cmdLine, L"--ui")) {
        int mode = UI_SETTINGS;
        if (wcsstr(cmdLine, L"firstrun")) mode = UI_FIRSTRUN;
        else if (wcsstr(cmdLine, L"about")) mode = UI_ABOUT;
        else if (wcsstr(cmdLine, L"guide")) mode = UI_GUIDE;
        else if (wcsstr(cmdLine, L"log")) mode = UI_LOG;
        else if (wcsstr(cmdLine, L"emoji")) mode = UI_EMOJI;
        return runUiHelper(inst, mode);
    }
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\LightKeyRunning");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {   // already running: opening the app again shows its window, like on macOS
        HWND t = FindWindowW(L"LightKeyTray", nullptr);
        if (t) { DWORD pid = 0; GetWindowThreadProcessId(t, &pid); AllowSetForegroundWindow(pid); PostMessageW(t, WM_APP + 3, 0, 0); }   // our foreground right goes to the running LightKey: its window comes to the front
        return 0;
    }
    if (lightkey::updater::installPendingAtLaunch()) return 0;   // an update downloaded earlier installs now and relaunches LightKey
    lightkey::prefs::migrateFromOpenKey();
    WNDCLASSW wc = {}; wc.lpfnWndProc = wndProc; wc.hInstance = inst; wc.lpszClassName = L"LightKeyTray";
    RegisterClassW(&wc);
    // hidden top-level, not HWND_MESSAGE: a message-only window gets no broadcasts (TaskbarCreated, WM_SETTINGCHANGE);
    // WS_EX_TOOLWINDOW keeps it out of the taskbar and Alt+Tab
    _hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"LightKeyTray", L"LightKey", 0, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    bool dark = darkTaskbar(); UINT dpi = GetDpiForWindow(_hwnd);
    _iconV = makeIcon(L'V', dark, dpi); _iconE = makeIcon(L'E', dark, dpi);
    _nid.cbSize = sizeof(_nid); _nid.hWnd = _hwnd; _nid.uID = 1; _nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; _nid.uCallbackMessage = WM_TRAY; _nid.hIcon = _iconV;
    wcscpy_s(_nid.szTip, L"LightKey");
    Shell_NotifyIconW(NIM_ADD, &_nid);
    lightkey::core::setLanguageObserver([](int lang) {
        updateTray(lang);
        if (HWND uih = FindWindowW(L"LightKeyUIHelper", nullptr))
            PostMessageW(uih, lightkey::core::WM_LIGHTKEY_LANG_CHANGED, (WPARAM)lang, 0);
    });
    if (!lightkey::core::start()) { MessageBoxW(nullptr, L"Không cài được bộ bắt phím (SetWindowsHookEx).", L"LightKey", MB_ICONERROR); return 1; }
    updateTray(lightkey::core::language());
    lightkey::core::setEmojiHotkeyHandler([] { PostMessageW(_hwnd, WM_LIGHTKEY_EMOJI, 0, 0); });   // not inside the hook: opening can take a moment
    if (!lightkey::prefs::has(L"FirstRunDone")) launchUiHelper(UI_FIRSTRUN);
    SetTimer(_hwnd, TIMER_FLUSH, 10000, nullptr);
    SetTimer(_hwnd, TIMER_TRIM, 5000, nullptr);
    SetTimer(_hwnd, TIMER_UPDATE_STARTUP, 20000, nullptr);
    SetTimer(_hwnd, TIMER_UPDATE_HOURLY, 60 * 60 * 1000, nullptr);
    lightkey::crash::checkAtLaunch();   // after a crash: ask to send the report (on its own thread)
    lightkey::site::start(_hwnd);   // per-website memory and password fields, read off the hook thread
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    ReleaseMutex(single); CloseHandle(single);
    return 0;
}
