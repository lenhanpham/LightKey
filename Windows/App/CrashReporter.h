// Crash reports, the Windows side of App/Model/CrashReporter.swift.
// At crash time a small text report (exception, module+offset of the fault and of each stack frame, LightKey and Windows
// versions, thread id) is written to %LOCALAPPDATA%\LightKey\Crashes\LightKey-YYYY-MM-DD-HHMMSS.txt. No typed text, no
// clipboard, no window titles, no minidump. On the next launch LightKey asks whether to send it (or sends it when the
// user chose "always") to lightkey.app/api/crash. The profile folder (C:\Users\<name>) is reduced to "~" before sending.
#pragma once
#include <windows.h>
namespace lightkey { namespace crash {
void install();               // as early as possible: unhandled exceptions, std::terminate, abort, pure call, invalid parameter
void selfTestIfAsked();       // hidden: "--crash-self-test" crashes with an access violation, "--crash-self-test=terminate" via std::terminate
void checkAtLaunch();         // after the tray is up: claims the newest unhandled report and starts --crash-send
int runOutOfProcess(const wchar_t* cmdLine);   // the --crash-send child: asks/sends the report passed on cmdLine, then exits
}}
