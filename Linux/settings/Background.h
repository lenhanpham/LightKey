// The background jobs that need no GTK: the update check and the crash report (upload, notification question). Shared by
// lightkey-settings (--check-update [--quiet], --crash-report [--dialog]: manual use, the menu's update check, the
// dialog) and lightkey-helper (Helper.cpp), which the engine starts for its daily check and after a crash: a notification
// with actions (notify-send -A) can wait hours for its answer, and GTK/libadwaita needn't stay loaded for that.
#pragma once
#include <string>
namespace bg {
void openUri(const char* uri);                            // xdg-open, detached
// ---- update check: lightkey.app/release.json has the Linux version under "linux"; packages install it (.deb/.rpm)
extern const char* const kDownload;                       // the download page the notification and the dialog open
std::string fetchRelease();                               // the latest Linux version, "" when it couldn't be read
bool newer(const std::string& a, const std::string& b);   // a > b, dotted numbers
void quietUpdateCheck();                                  // the daily check: a notification only when there is a newer version (waits for it)
// ---- crash reports (Linux/ibus/Crash.h writes them)
extern const char* const kCrashTitle;
extern const char* const kCrashBody;
/// Upload one report (blocking, curl). Returns the server's answer ({"ok":true,"id":N}) or "" on failure.
std::string sendReport(const std::string& path);
/// The question as a notification: blocks until the user picks an action or closes it, and acts on the answer (sends,
/// CrashReportsAuto for "always"). False when it couldn't be shown (no notification server with actions).
bool askWithNotification(const std::string& report);
/// Validates a report filename (basename only, inside crash::dir()) and returns its full path, or "" if invalid/missing.
std::string resolveReport(const std::string& name);
}
