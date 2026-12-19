#undef WIN32_LEAN_AND_MEAN   // UIAutomation needs the OLE/RPC types windows.h leaves out (before any header pulls windows.h in)
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomation.h>
#include "Site.h"
#include "Prefs.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace lightkey { namespace site {

// Everything UI Automation runs on two threads of its own, each with its own client (COM is per thread). The keyboard
// and mouse hooks run on the main thread: a UIA call into a busy browser blocks for seconds, and the cursor would
// crawl until it returned.

bool isBrowser(const std::wstring& exeIn) {
    std::wstring exe = exeIn; std::transform(exe.begin(), exe.end(), exe.begin(), ::towlower);
    static const wchar_t* list[] = {L"chrome.exe", L"msedge.exe", L"brave.exe", L"vivaldi.exe", L"opera.exe", L"opera_gx.exe", L"firefox.exe", L"chromium.exe", L"arc.exe"};
    for (auto b : list) if (exe == b) return true;
    return false;
}

static bool looksLikeUrl(const std::wstring& v) {
    if (v.empty() || v.size() > 2048) return false;
    if (v.rfind(L"http://", 0) == 0 || v.rfind(L"https://", 0) == 0) return true;
    if (v.find(L' ') != std::wstring::npos) return false;
    size_t dot = v.find(L'.');
    return dot != std::wstring::npos && dot > 0 && dot + 1 < v.size();
}

static std::wstring hostOf(std::wstring v) {
    if (v.rfind(L"file:", 0) == 0) return L"";   // a local file has no site
    size_t p = v.find(L"://"); if (p != std::wstring::npos) v = v.substr(p + 3);
    size_t e = v.find_first_of(L"/?#:"); if (e != std::wstring::npos) v = v.substr(0, e);
    std::transform(v.begin(), v.end(), v.begin(), ::towlower);
    if (v.rfind(L"www.", 0) == 0) v = v.substr(4);
    if (v.find(L'.') == std::wstring::npos && v != L"localhost") return L"";   // "C:/vk/x.html", "edge", a search: not a site
    return v;
}

/// The exe of the window in front (not core::frontAppName(): that string is the main thread's).
static std::wstring frontExe(HWND w) {
    DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return L"";
    wchar_t path[MAX_PATH] = {0}; DWORD n = MAX_PATH; std::wstring name;
    if (QueryFullProcessImageNameW(p, 0, path, &n)) { std::wstring s(path); size_t i = s.find_last_of(L'\\'); name = i == std::wstring::npos ? s : s.substr(i + 1); }
    CloseHandle(p);
    return name;
}

/// The ValuePattern value of an element; false when it has none or it cannot be read (the element is gone).
static bool readValue(IUIAutomationElement* el, std::wstring& out) {
    IUIAutomationValuePattern* vp = nullptr; bool ok = false;
    if (SUCCEEDED(el->GetCurrentPatternAs(UIA_ValuePatternId, IID_IUIAutomationValuePattern, (void**)&vp)) && vp) {
        BSTR b = nullptr; if (SUCCEEDED(vp->get_CurrentValue(&b)) && b) { out.assign(b, SysStringLen(b)); SysFreeString(b); ok = true; }
        vp->Release();
    }
    return ok;
}

// The address bar found last time and the window it is in (worker thread only): read straight away on the next tick
// instead of walking every Edit of the whole browser window (FindAll) each second.
static IUIAutomationElement* _bar = nullptr;
static HWND _barWindow = nullptr;
static void dropBar() { if (_bar) { _bar->Release(); _bar = nullptr; } _barWindow = nullptr; }

/// Reads the address bar of the foreground browser; empty when no URL. The caller checks that it is a browser.
static std::wstring currentHost(IUIAutomation* uia, HWND w) {
    if (_barWindow != w) dropBar();
    if (_bar) {   // the cached bar: its value, when that gives a host; otherwise the full search below decides, as before
        std::wstring v;
        if (!readValue(_bar, v)) dropBar();
        else if (looksLikeUrl(v)) { std::wstring h = hostOf(v); if (!h.empty()) return h; }
    }
    IUIAutomationElement* root = nullptr; if (FAILED(uia->ElementFromHandle(w, &root)) || !root) { dropBar(); return L""; }
    std::wstring host;
    VARIANT vt; vt.vt = VT_I4; vt.lVal = UIA_EditControlTypeId;
    IUIAutomationCondition* cond = nullptr;
    if (SUCCEEDED(uia->CreatePropertyCondition(UIA_ControlTypePropertyId, vt, &cond)) && cond) {
        IUIAutomationElementArray* arr = nullptr;
        if (SUCCEEDED(root->FindAll(TreeScope_Descendants, cond, &arr)) && arr) {
            int n = 0; arr->get_Length(&n);
            bool firstValue = true;   // only the first Edit with a value is cached: that is the address bar (the toolbar comes before the page)
            for (int i = 0; i < n && n < 200 && host.empty(); i++) {
                IUIAutomationElement* el = nullptr; if (FAILED(arr->GetElement(i, &el)) || !el) continue;
                std::wstring v;
                if (readValue(el, v)) {
                    if (looksLikeUrl(v)) host = hostOf(v);
                    if (!host.empty() && firstValue) { dropBar(); _bar = el; _barWindow = w; el = nullptr; }   // the cache keeps the reference
                    firstValue = false;
                }
                if (el) el->Release();
            }
            arr->Release();
        }
        cond->Release();
    }
    root->Release();
    return host;
}

/// LightKey's own windows (including the out-of-process --ui helper) are in front: no site or password field to read there.
static bool ownWindowInFront(HWND w) {
    if (!w) return false;
    DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId()) return true;
    wchar_t cls[32] = {0};
    return GetClassNameW(w, cls, 32) >= 8 && wcsncmp(cls, L"LightKey", 8) == 0;
}

/// A UI Automation client for the calling thread (COM is per thread), or null when it cannot be created.
/// Windows 8+ gets timeouts, so a hung app costs the calling thread 2 s, not the default 20.
static IUIAutomation* createUia() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IUIAutomation2* uia2 = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&uia2)))) {
        uia2->put_ConnectionTimeout(1000); uia2->put_TransactionTimeout(2000); return uia2;
    }
    IUIAutomation* uia = nullptr;
    return SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&uia))) ? uia : nullptr;
}

/// Waits up to ms (INFINITE: no timeout) for the event (null: only the timeout), pumping the messages COM in an STA needs.
/// Returns true when the event fired.
static bool waitPumping(HANDLE ev, DWORD ms) {
    bool forever = ms == INFINITE && ev;
    ULONGLONG end = GetTickCount64() + ms;
    for (;;) {
        ULONGLONG now = GetTickCount64(); DWORD left = forever ? INFINITE : (end > now ? (DWORD)(end - now) : 0);
        DWORD r = MsgWaitForMultipleObjects(ev ? 1 : 0, ev ? &ev : nullptr, FALSE, left, QS_ALLINPUT);
        MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (ev && r == WAIT_OBJECT_0) return true;
        if (r != (ev ? WAIT_OBJECT_0 + 1 : WAIT_OBJECT_0) || (!forever && GetTickCount64() >= end)) return false;
    }
}

// Password focus: one atomic word, the focus generation (bumped on every focus change) above a 2-bit state.
// A focus change sets "unknown", which counts as a password field: until UI Automation answers, keys go through
// unchanged and stay out of the typing log. A check publishes its answer only if no focus change came in meanwhile,
// so an older answer never overwrites a newer focus. "Assumed plain" is plain without a UI Automation read (LightKey's
// own window in front, no UI Automation client): it converts keys like plain, but never vouches for an element.
enum { FOCUS_PLAIN = 0, FOCUS_PASSWORD = 1, FOCUS_UNKNOWN = 2, FOCUS_ASSUMED_PLAIN = 3, FOCUS_STATE = 3 };
static std::atomic<unsigned long long> _focus{FOCUS_ASSUMED_PLAIN};
static HANDLE _wake = nullptr;   // pollPassword(): check now instead of at the next second

// Idle: no key, click, focus or foreground change for ACTIVE_MS. The worker then stops its 1 s poll (a cross-process UI
// Automation call each second) and waits on _wake alone; the first key or click wakes it, and it checks right away.
static const ULONGLONG ACTIVE_MS = 10000;
static std::atomic<ULONGLONG> _lastActivity{0};   // GetTickCount64() of the latest input or focus event
static std::atomic<bool> _idleWait{false};        // the worker is (about to be) in its untimed wait
void noteInput() {
    // every key-down and click on the hook thread: GetTickCount64 reads shared memory (no system call); SetEvent only
    // for the first input after an idle period. Store, then load, against the worker's store, then load (both
    // sequentially consistent): one of the two always sees the other, so the wake-up is never lost.
    _lastActivity.store(GetTickCount64());
    if (_idleWait.load() && _idleWait.exchange(false) && _wake) SetEvent(_wake);
}
static void markFocusUnknown() {
    unsigned long long v = _focus.load();
    while (!_focus.compare_exchange_weak(v, ((v & ~(unsigned long long)FOCUS_STATE) + 4) | FOCUS_UNKNOWN)) {}
}
/// The worker's wait between checks: the 1 s poll while the user is active, else until _wake (input, a focus change,
/// a setting change). The flag is published before the last look at the clock, so input arriving meanwhile still wakes it.
/// Entering idle marks the focus unknown so a field that became a password field without a focus event during idle is
/// re-checked before the first key back is converted or logged.
static void waitForWork() {
    if (GetTickCount64() - _lastActivity.load() < ACTIVE_MS) { waitPumping(_wake, 1000); return; }
    _idleWait.store(true);
    if (GetTickCount64() - _lastActivity.load() >= ACTIVE_MS) {
        markFocusUnknown();
        waitPumping(_wake, INFINITE);
    }
    _idleWait.store(false);
}
struct FocusKey {
    HWND hwnd; LONG object, child;
    bool operator==(const FocusKey& o) const { return hwnd == o.hwnd && object == o.object && child == o.child; }
};
static FocusKey _lastFocus = {};   // the element of the latest focus event (main thread only)

// A focus event names its element by hwnd + idObject + idChild, the only identity the main thread gets without a UI
// Automation call. Some apps report the same triple for different fields; the password thread notices (the same
// triple, another UI Automation runtime ID) and lists the triple here: its focus events always wait for the check.
static std::mutex _focusMutex;
static FocusKey _eventKey = {};               // _lastFocus, for the password thread
static std::vector<FocusKey> _ambiguous;      // triples seen naming more than one element
static bool isAmbiguous(const FocusKey& k) {
    std::lock_guard<std::mutex> g(_focusMutex);
    for (const auto& a : _ambiguous) if (a == k) return true;
    return false;
}

bool focusedIsPassword() { int s = (int)(_focus.load() & FOCUS_STATE); return s == FOCUS_PASSWORD || s == FOCUS_UNKNOWN; }
void pollPassword(HWND hwnd, LONG idObject, LONG idChild) {
    FocusKey key = {hwnd, idObject, idChild};
    bool same = key == _lastFocus;
    _lastFocus = key;
    { std::lock_guard<std::mutex> g(_focusMutex); _eventKey = key; }
    unsigned long long v = _focus.load();
    _lastActivity.store(GetTickCount64());   // a focus change keeps the 1 s poll going like input does
    // the element already read by UI Automation and found plain (editors and web pages fire focus events while you type):
    // keep converting the keys and re-check quietly; a password answer still lands, as the generation is the same
    if (same && (v & FOCUS_STATE) == FOCUS_PLAIN && !isAmbiguous(key)) { if (_wake) SetEvent(_wake); return; }
    markFocusUnknown();
    if (_wake) SetEvent(_wake);
}
/// Publishes a check's answer, unless the focus changed since the check started (then a newer check is on its way).
static void publishFocus(unsigned long long seen, int state) {
    _focus.compare_exchange_strong(seen, (seen & ~(unsigned long long)FOCUS_STATE) | state);
}

/// The UI Automation runtime ID of an element (empty when it has none).
static std::vector<int> runtimeId(IUIAutomationElement* el) {
    std::vector<int> id; SAFEARRAY* sa = nullptr;
    if (FAILED(el->GetRuntimeId(&sa)) || !sa) return id;
    LONG lo = 0, hi = -1; int* data = nullptr;
    if (SUCCEEDED(SafeArrayGetLBound(sa, 1, &lo)) && SUCCEEDED(SafeArrayGetUBound(sa, 1, &hi)) && SUCCEEDED(SafeArrayAccessData(sa, (void**)&data))) {
        id.assign(data, data + (hi - lo + 1)); SafeArrayUnaccessData(sa);
    }
    SafeArrayDestroy(sa);
    return id;
}

/// Fast-path password check for standard Win32 Edit/RichEdit controls without loading COM/UIAutomation.
/// Returns: 1 = password, 0 = plain Win32 Edit, -1 = not a standard Win32 Edit (fall back to UIA).
static int win32PasswordCheck(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return -1;
    wchar_t cls[64] = {0};
    if (!GetClassNameW(hwnd, cls, 64)) return -1;
    if (_wcsicmp(cls, L"Edit") != 0 && _wcsnicmp(cls, L"RichEdit", 8) != 0 && _wcsicmp(cls, L"RICHEDIT50W") != 0) return -1;
    if (GetWindowLongW(hwnd, GWL_STYLE) & ES_PASSWORD) return 1;
    DWORD_PTR ch = 0;
    if (SendMessageTimeoutW(hwnd, EM_GETPASSWORDCHAR, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 150, &ch))
        return ch != 0 ? 1 : 0;
    return -1;
}

// The site thread hands the host over here, with the window it was read from; WM_SITE carries no pointer the main
// thread would have to trust.
static std::mutex _hostMutex;
static std::wstring _host;
static HWND _hostWindow = nullptr;
std::wstring lastHost(HWND* window) { std::lock_guard<std::mutex> g(_hostMutex); *window = _hostWindow; return _host; }

static std::atomic<bool> _siteEnabled{false};    // SmartSwitchPerSite && UseSmartSwitchKey, refreshed by reloadSettings()
static HWND _owner = nullptr;

/// Single consolidated worker thread for password checks and optional per-site memory (128 KB stack, single COM STA
/// and single IUIAutomation client, lazily created only when Win32 fast-path cannot decide or a browser needs URL read).
static DWORD WINAPI runWorker(LPVOID) {
    IUIAutomation* uia = nullptr;
    FocusKey plainKey = {}; std::vector<int> plainId;
    HWND lastForeground = nullptr; DWORD lastPid = 0; bool lastBrowser = false;
    ULONGLONG nextSiteCheck = 0;
    for (;;) {
        waitForWork();
        HWND fg = GetForegroundWindow();
        unsigned long long seen = _focus.load();
        if (ownWindowInFront(fg)) {
            publishFocus(seen, FOCUS_ASSUMED_PLAIN);
        } else {
            FocusKey key; { std::lock_guard<std::mutex> g(_focusMutex); key = _eventKey; }
            int fast = win32PasswordCheck(key.hwnd);
            if (fast >= 0) {
                publishFocus(seen, fast == 1 ? FOCUS_PASSWORD : FOCUS_PLAIN);
            } else {
                if (!uia) uia = createUia();
                if (!uia) {
                    publishFocus(seen, FOCUS_ASSUMED_PLAIN);
                } else {
                    IUIAutomationElement* el = nullptr; BOOL pw = FALSE;
                    if (FAILED(uia->GetFocusedElement(&el)) || !el) {
                        publishFocus(seen, FOCUS_ASSUMED_PLAIN);
                    } else {
                        el->get_CurrentIsPassword(&pw); std::vector<int> id = runtimeId(el); el->Release();
                        if (((_focus.load() ^ seen) & ~(unsigned long long)FOCUS_STATE) == 0 && !id.empty()) {
                            if (key == plainKey && !plainId.empty() && id != plainId) {
                                std::lock_guard<std::mutex> g(_focusMutex);
                                if (_ambiguous.size() >= 64) _ambiguous.clear();
                                bool listed = false; for (const auto& a : _ambiguous) if (a == key) listed = true;
                                if (!listed) _ambiguous.push_back(key);
                            }
                            if (!pw) { plainKey = key; plainId = id; }
                        }
                        publishFocus(seen, pw ? FOCUS_PASSWORD : FOCUS_PLAIN);
                    }
                }
            }
        }
        // Per-site memory (off by default, D15): only polled at most once per second when enabled
        ULONGLONG now = GetTickCount64();
        if (now >= nextSiteCheck) {
            nextSiteCheck = now + 1000;
            if (!_siteEnabled.load()) {
                dropBar();   // per-site memory off: keep no element of the browser
                if (!ownWindowInFront(fg)) {
                    bool hadHost = false;
                    { std::lock_guard<std::mutex> g(_hostMutex); hadHost = !_host.empty(); _host.clear(); _hostWindow = fg; }
                    if (hadHost && _owner) PostMessageW(_owner, WM_SITE, 0, 0);
                }
            } else if (!ownWindowInFront(fg)) {
                DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
                if (fg != lastForeground || pid != lastPid) {
                    lastForeground = fg; lastPid = pid;
                    dropBar();   // another window: its own address bar is searched for
                    lastBrowser = isBrowser(frontExe(fg));
                }
                std::wstring host;
                if (lastBrowser) {
                    if (!uia) uia = createUia();
                    if (uia) host = currentHost(uia, fg);
                }
                { std::lock_guard<std::mutex> g(_hostMutex); _host = host; _hostWindow = fg; }
                if (_owner) PostMessageW(_owner, WM_SITE, 0, 0);
            }
        }
    }
    return 0;
}

void reloadSettings() {
    bool enabled = prefs::getInt(L"SmartSwitchPerSite", 0) != 0 && prefs::getInt(L"UseSmartSwitchKey", 1) != 0;
    _siteEnabled.store(enabled);
    if (_wake) SetEvent(_wake);
}

void start(HWND owner) {
    if (_wake) return;
    _owner = owner;
    _wake = CreateEventW(nullptr, FALSE, TRUE, nullptr);        // signaled: the first check runs right away
    reloadSettings();
    HANDLE t = CreateThread(nullptr, 128 * 1024, runWorker, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (t) CloseHandle(t);
}

}}
