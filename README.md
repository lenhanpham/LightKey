<p align="center">
  <a href="https://github.com/lenhanpham/LightKey">
    <picture>
      <img src="site-shots/lightkey.png" alt="LightKey"  style="width: 50%;">
    </picture>
  </a>
</p>
<p align="center">
  <a href="https://en.cppreference.com/w/cpp/17">
    <img src="https://img.shields.io/badge/C%2B%2B-17-blue.svg" alt="C++17">
  </a>
  <a href="./LICENSE">
    <img src="https://img.shields.io/badge/License-GPL--3.0-green.svg" alt="License">
  </a>
  <a href="https://github.com/lenhanpham/LightKey/actions/workflows/engine-rules.yml">
    <img src="https://github.com/lenhanpham/LightKey/actions/workflows/engine-rules.yml/badge.svg" alt="Build Status">
  </a>
  <a href="https://github.com/lenhanpham/LightKey/actions/workflows/windows.yml">
    <img src="https://github.com/lenhanpham/LightKey/actions/workflows/windows.yml/badge.svg" alt="Build Status">
  </a>
  <a href="https://github.com/lenhanpham/LightKey/actions/workflows/linux.yml">
    <img src="https://github.com/lenhanpham/LightKey/actions/workflows/linux.yml/badge.svg" alt="Build Status">
  </a>
  <a href="https://github.com/lenhanpham/LightKey/actions/workflows/android.yml">
    <img src="https://github.com/lenhanpham/LightKey/actions/workflows/android.yml/badge.svg" alt="Build Status">
  </a>
</p>


**LightKey** is Vietnamese typing keyboard for macOS, Windows, Linux, iOS and Android that switches between Vietnamese and English for you. LightKey was born to have a really optinized Vietnamse typing engine while it has most of smart and convenient features of a Vietnamese typing keyboard.

## Features

- **Telex** with modern or classic tone placement (hoà / hòa), spell checking, and keeping your keys as typed when a word isn't Vietnamese.
- **Auto switch:**
  - `more` → stays English;
  - `treen` → `trên`;
  - `truowfng`, `truongwf`, `truwownfg` → `trường`;
  - `this makes sense` comes out right in Vietnamese mode, because ambiguous words are fixed once the context is clear.
- **Programming-aware:**
  - `var`, `const`, `git push`, `obj.dir` and `my_var` are left alone.
- **Undo:** press Delete right after an automatic fix to undo it.
- **Remembers the language** for each app, and for each website in Chrome, Safari, Arc, Brave, Edge, Vivaldi and Opera.
- **Switch hotkey:** a key with modifiers, or modifiers alone (⌃⇧), with an optional beep.
- **Works with Dvorak and other layouts:** LightKey steps aside automatically for other input languages (Japanese, Chinese…).

## Build

Requires Xcode and [XcodeGen](https://github.com/yonaskolb/XcodeGen).

```sh
xcodegen generate
xcodebuild -project LightKey.xcodeproj -scheme LightKey -configuration Release build
```

LightKey needs Accessibility permission (to read and rewrite keystrokes). On first launch it walks you through granting it.

## Debug typing log

For tuning auto switch, turn on Gỡ lỗi → Ghi nhật ký gõ in the menu bar. It counts manual vs automatic switches and writes a record with the time, app bundle ID, and site host for each switch. It also (optionally) records the keys of each word to `~/Library/Application Support/LightKey/typing-log.jsonl`. Recording keys is a separate switch in the log window and is off by default, so by default the file has no key text. When on, it skips password fields, password managers and standalone terminals, but not terminals built into other apps (VS Code, Cursor, JetBrains…), where a `sudo` or `ssh` password can be recorded: leave it off, or check the file before sharing it. The log itself is off by default. Analyze with `Tools/autoswitch/analyze_log.py`.

## Engine tests

Every typing rule is locked down by tests: rule-tagged cases, golden snapshots of typing a mixed Vietnamese/English corpus, and every Vietnamese syllable.

```sh
Tools/autoswitch/check.sh
```

See [DECISIONS.md](DECISIONS.md) for every rule and why it exists.

## Contributing

Pull requests are welcome, AI-written code included. Show the problem with a screenshot or video, describe the
before and after, and add test cases. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License and credits

LightKey is created based on ViKey. ViKey is a fork of OpenKey and developed by [Tony Dinh](https://tonydinh.com) (Đinh Quang Trung, [@trungdq88](https://github.com/trungdq88)). Free and open source under GPL-3.0. See [LICENSE](LICENSE); based on [OpenKey](https://github.com/tuyenvm/OpenKey) by Tuyen Mai.
