// The emoji picker on Windows, 1:1 with App/Views/EmojiPicker.swift: a hotkey (off by default, set in the main
// window) opens a borderless popup in the middle of the screen with the mouse. Typing searches in English,
// Vietnamese and Telex keys (App/Model/EmojiSearch.swift), arrows move, Enter types the emoji into the app that
// was in front, Esc clears the search then closes. The popup never takes the focus: the keys reach it through
// the keyboard hook (Core.cpp), so that app keeps its cursor.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace lightkey { namespace emoji {

void install(HINSTANCE inst);   // at launch: remembers the instance; the index and popup load on first open
void toggle();
void open();
void close();
bool isOpen();
void languageChanged(int lang);
void settingsChanged();         // EmojiPicker / EmojiHotkey changed: turning the picker off frees its index and window

/// A small Telex reader for search text ("nguwaj" -> "ngựa"); exposed for tests.
std::wstring telexConvert(const std::wstring& s);

}} // namespace
