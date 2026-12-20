// The keyboard core on Windows: the low-level keyboard/mouse hooks that feed the Telex engine,
// smart switch per app/website, auto switch by typing, and the typing log. A port of
// App/Core/LightKeyCore.mm (macOS) with the same behavior, decision for decision.
#pragma once
#include <windows.h>
#include <string>
#include <functional>

namespace lightkey { namespace core {

bool start();                       // install hooks (needs a message loop on the calling thread)
void stop();
void flushForExit();                // persists pending typing-log counters/lines and dirty smart-switch recency (WM_ENDSESSION / stop)
bool isRunning();
int language();                     // 0 English, 1 Vietnamese
void setLanguageByUser(int lang);   // from the tray menu / settings window
void setLanguageQuiet(int lang, bool rememberForContext = false);    // set language without the 5 s pause or a log entry
void reloadSettings();              // after a setting changed in the registry
void onForegroundChanged();         // called by the foreground WinEvent hook
void onSiteChanged(const std::wstring& host);   // per-site memory (Phase 3)
std::wstring frontAppName();

// The app in front, for the tray menu (MenuBarContent.swift): excluded apps (ExcludedApps.h) and auto switch per app.
bool frontAppExcluded();
bool excludedAppInFront();          // frontAppExcluded(), unless one of LightKey's own windows is in front (the Guide's practice)
bool autoSwitchForFrontApp();          // its own choice, else "AutoSwitchByTyping"
void setAutoSwitchForFrontApp(bool on);
std::wstring frontAppDisplayName();    // "Google Chrome" (the exe's description), else the exe name

/// Called on the UI thread whenever the language changes (menu icon, settings window).
void setLanguageObserver(std::function<void(int)> f);

// Emoji picker (Settings.cpp): called on the hook thread when its hotkey is pressed (EmojiPicker / EmojiHotkey prefs).
void setEmojiHotkeyHandler(std::function<void()> f);
/// While open, key downs go to the picker window as WM_APP+10 (wParam = VK, lParam = modifier flags: 1 Shift,
/// 2 Ctrl, 4 Alt, 8 Win, 16 Caps Lock); Windows' shortcuts (Alt+Tab, Win+D) or a click outside it post WM_APP+11
/// (close) and go on as usual, media keys just go on. The app in front keeps its cursor.
void setEmojiPickerOpen(bool open, HWND picker);
/// Forget the word being typed (the cursor moved to another field without a click).
void resetTyping();
/// Types text into the focused app (KEYEVENTF_UNICODE; surrogate pairs for astral emoji).
/// When target is non-null, refuses to insert if target is no longer the foreground window or the picker is closing.
bool insertText(const std::wstring& text, HWND target = nullptr);

// Typing log
std::wstring typingLogPath();
void flushTypingLog();               // the pending lines and the day's counters (TLStat_*), written out
void clearTypingLog();
bool typingLogEnabled();             // TypingLogEnabled as of the last reloadSettings() (the tray arms its flush timer by it)

/// Out-of-process UI helper mode (--ui): core::* calls forward via IPC to the resident LightKeyTray window.
void setUiHelperMode(bool on);
static const UINT WM_LIGHTKEY_GETLANG      = WM_APP + 20;
static const UINT WM_LIGHTKEY_SETLANG_USER = WM_APP + 21;
static const UINT WM_LIGHTKEY_RESET_TYPING = WM_APP + 22;
static const UINT WM_LIGHTKEY_FLUSH_LOG    = WM_APP + 23;
static const UINT WM_LIGHTKEY_CLEAR_LOG    = WM_APP + 24;
static const UINT WM_LIGHTKEY_EMOJI_STATE  = WM_APP + 25;
static const UINT WM_LIGHTKEY_LANG_CHANGED = WM_APP + 26;
static const UINT WM_LIGHTKEY_UI_SHOW      = WM_APP + 27;
static const ULONG_PTR COPYDATA_INSERT_TEXT = 0x4C4B454D;   // "LKEM"

}} // namespace
