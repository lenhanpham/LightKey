// lightkey-helper: the engine's background jobs without GTK (GLib only), installed next to ibus-engine-lightkey.
//   --check-update   the daily check (Tự động cập nhật): a notification when lightkey.app has a newer version
//   --crash-report   after a crash: send the report (CrashReportsAuto) or ask first with a notification
// Both wait on notify-send -A until the notification is answered or closed, sometimes for hours: here that is a small
// process instead of lightkey-settings with GTK and libadwaita loaded, and never an open Settings window (lightkey-settings
// took the job over D-Bus and its window froze while the notification waited). The same steps as lightkey-settings'
// (Background.cpp, CrashReport.cpp); without a notification server with actions the question is its dialog, as before.
#include "Background.h"
#include "../ibus/Prefs.h"
#include "../ibus/Crash.h"
#include <glib.h>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
using namespace lightkey;

static int crashReport() {
    std::vector<std::string> files = crash::pending();
    if (files.empty()) return 0;
    std::string report = files.front();
    int seenBefore = prefs::getInt("CrashReportsSeenUntil", 0);
    prefs::setInt("CrashReportsSeenUntil", (int)time(nullptr));   // handled, whatever the answer (an engine start while this waits doesn't ask again)
    if (prefs::getInt("CrashReportsAuto", 0)) { bg::sendReport(report); return 0; }
    if (bg::askWithNotification(report)) return 0;
    // no notification server with actions: lightkey-settings asks with its dialog. It finds the same newest report and
    // marks it handled itself, so it is pending again until then (lightkey-settings missing: asked after the next crash
    // check, as when the engine couldn't start it)
    prefs::setInt("CrashReportsSeenUntil", seenBefore);
    gchar* argv[] = {(gchar*)"lightkey-settings", (gchar*)"--crash-report", (gchar*)"--dialog", nullptr};
    return g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr) ? 0 : 1;
}

int main(int argc, char** argv) {
    std::string mode;
    for (int i = 1; i < argc; i++) if (!strncmp(argv[i], "--", 2) && strcmp(argv[i], "--quiet") != 0) mode = argv[i];   // --quiet: lightkey-settings' spelling, accepted
    if (mode == "--check-update") { bg::quietUpdateCheck(); return 0; }
    if (mode == "--crash-report") return crashReport();
    g_printerr("usage: lightkey-helper --check-update | --crash-report\n");
    return 2;
}
