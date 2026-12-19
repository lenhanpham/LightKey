// See Background.h. GLib only (g_spawn_*, temp dir): compiled into lightkey-settings and lightkey-helper.
// The crash report has no typed text: signal, fault address, backtrace (module+offset), LightKey version; the home folder
// is reduced to "~". Sent with curl (already a package dependency) to lightkey.app/api/crash.
#include "Background.h"
#include "../ibus/Prefs.h"
#include "../ibus/Crash.h"
#include <glib.h>
#include <glib/gstdio.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sys/stat.h>
#include <sys/utsname.h>
#ifndef LIGHTKEY_VERSION
#define LIGHTKEY_VERSION "0.0.0"
#endif
using namespace lightkey;
namespace bg {
void openUri(const char* uri) { gchar* argv[] = {(gchar*)"xdg-open", (gchar*)uri, nullptr}; g_spawn_async(nullptr, argv, nullptr, (GSpawnFlags)(G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, nullptr, nullptr); }

// ---- update check ----------------------------------------------------------------------------------------------
const char* const kDownload = "https://lightkey.app/download#linux";
std::string fetchRelease() {
    const char* url = getenv("LIGHTKEY_RELEASE_URL"); if (!url || !*url) url = "https://lightkey.app/release.json";   // override for tests
    gchar* argv[] = {(gchar*)"curl", (gchar*)"-fsSL", (gchar*)"--max-time", (gchar*)"15", (gchar*)"--max-filesize", (gchar*)"65536", (gchar*)url, nullptr};
    gchar* out = nullptr; gint status = 0;
    if (!g_spawn_sync(nullptr, argv, nullptr, (GSpawnFlags)(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, &out, nullptr, &status, nullptr) || status != 0) { g_free(out); return ""; }
    std::string s = out ? out : ""; g_free(out);
    size_t p = s.find("\"linux\""); if (p == std::string::npos) return "";
    p = s.find("\"version\"", p); if (p == std::string::npos) return "";
    p = s.find('"', s.find(':', p)); size_t e = s.find('"', p + 1); if (p == std::string::npos || e == std::string::npos) return "";
    return s.substr(p + 1, e - p - 1);
}
bool newer(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        long x = strtol(a.c_str() + i, nullptr, 10), y = strtol(b.c_str() + j, nullptr, 10);
        if (x != y) return x > y;
        i = a.find('.', i); j = b.find('.', j); i = i == std::string::npos ? a.size() : i + 1; j = j == std::string::npos ? b.size() : j + 1;
    }
    return false;
}
void quietUpdateCheck() {
    std::string latest = fetchRelease();
    if (latest.empty() || !newer(latest, LIGHTKEY_VERSION)) return;
    std::string title = "LightKey " + latest + " đã có", body = std::string("Bạn đang dùng bản ") + LIGHTKEY_VERSION + ".";
    gchar* argv[] = {(gchar*)"notify-send", (gchar*)"-a", (gchar*)"LightKey", (gchar*)"-i", (gchar*)"lightkey", (gchar*)"-A", (gchar*)"open=Tải về", (gchar*)title.c_str(), (gchar*)body.c_str(), nullptr};
    gchar* out = nullptr;
    if (g_spawn_sync(nullptr, argv, nullptr, (GSpawnFlags)(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, &out, nullptr, nullptr, nullptr) && out && g_str_has_prefix(out, "open")) openUri(kDownload);
    g_free(out);
}

// ---- crash reports ---------------------------------------------------------------------------------------------
const char* const kCrashTitle = "LightKey vừa bị thoát đột ngột";
const char* const kCrashBody = "Gửi báo cáo lỗi để LightKey sửa lỗi này? Báo cáo chỉ có thông tin kỹ thuật: vị trí lỗi trong mã, phiên bản LightKey và Linux. Không có chữ bạn đã gõ.";
static std::string osDescription() {   // "Ubuntu 24.04.1 LTS, Linux 6.8.0-45-generic aarch64"
    std::string name = "Linux";
    std::ifstream f("/etc/os-release"); std::string l;
    while (std::getline(f, l)) if (l.rfind("PRETTY_NAME=", 0) == 0) { name = l.substr(12); if (name.size() >= 2 && (name[0] == '"' || name[0] == '\'')) name = name.substr(1, name.size() - 2); }
    struct utsname u; if (uname(&u) == 0) name += std::string(", ") + u.sysname + " " + u.release + " " + u.machine;
    return name.substr(0, 120);
}
static void logLine(const std::string& s) {
    std::ofstream(crash::dir() + "/sent.log", std::ios::app) << (long)time(nullptr) << " " << s << "\n";
}
std::string sendReport(const std::string& path) {
    std::ifstream f(path, std::ios::binary); if (!f) return "";
    // at most 1.9 MB, and no more than the file has (a report is a few KB): the buffer isn't 1.9 MB for every report
    static const size_t kMaxReportBytes = 1900000;
    struct stat st; size_t want = stat(path.c_str(), &st) == 0 ? std::min((size_t)std::max<off_t>(st.st_size, 0), kMaxReportBytes) : kMaxReportBytes;
    std::string text(want, '\0');
    f.read(&text[0], (std::streamsize)want);
    text.resize((size_t)f.gcount());
    std::string home = g_get_home_dir(); if (home.size() > 1) for (size_t p = 0; (p = text.find(home, p)) != std::string::npos; ) { text.replace(p, home.size(), "~"); p += 1; }
    gchar* tmpDir = g_dir_make_tmp("lightkey-crash-XXXXXX", nullptr); if (!tmpDir) return "";
    std::string name = path.substr(path.rfind('/') + 1), tmp = std::string(tmpDir) + "/" + name;
    { std::ofstream o(tmp, std::ios::binary); o << text; }
    const char* url = getenv("LIGHTKEY_CRASH_URL"); if (!url || !*url) url = "https://lightkey.app/api/crash";   // override for tests
    std::string fPlatform = "platform=linux", fVersion = std::string("version=") + LIGHTKEY_VERSION, fOs = "os=" + osDescription();
    std::string fReport = "report=@" + tmp + ";filename=" + name + ";type=text/plain";
    gchar* argv[] = {(gchar*)"curl", (gchar*)"-sS", (gchar*)"--max-time", (gchar*)"30",
        (gchar*)"--form-string", (gchar*)fPlatform.c_str(), (gchar*)"--form-string", (gchar*)fVersion.c_str(), (gchar*)"--form-string", (gchar*)fOs.c_str(),
        (gchar*)"-F", (gchar*)fReport.c_str(), (gchar*)url, nullptr};
    gchar* out = nullptr; gint status = 0;
    bool ran = g_spawn_sync(nullptr, argv, nullptr, (GSpawnFlags)(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, &out, nullptr, &status, nullptr);
    std::string resp = ran && status == 0 && out ? out : ""; g_free(out);
    g_unlink(tmp.c_str()); g_rmdir(tmpDir); g_free(tmpDir);
    bool ok = resp.find("\"ok\":true") != std::string::npos;
    logLine((ok ? "sent " : "failed ") + name + " " + resp);
    g_printerr("LightKey crash report %s: %s\n", ok ? "sent" : "not sent", resp.c_str());
    return ok ? resp : "";
}
bool askWithNotification(const std::string& report) {
    gchar* argv[] = {(gchar*)"notify-send", (gchar*)"-a", (gchar*)"LightKey", (gchar*)"-i", (gchar*)"lightkey", (gchar*)"-u", (gchar*)"normal",
        (gchar*)"-A", (gchar*)"send=Gửi báo cáo", (gchar*)"-A", (gchar*)"always=Luôn gửi, không hỏi lại", (gchar*)"-A", (gchar*)"no=Không gửi",
        (gchar*)kCrashTitle, (gchar*)kCrashBody, nullptr};
    gchar* out = nullptr; gint status = 0;
    if (!g_spawn_sync(nullptr, argv, nullptr, (GSpawnFlags)(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, &out, nullptr, &status, nullptr) || status != 0) { g_free(out); return false; }
    std::string a = out ? out : ""; g_free(out);
    if (a.rfind("always", 0) == 0) prefs::setInt("CrashReportsAuto", 1);
    if (a.rfind("send", 0) == 0 || a.rfind("always", 0) == 0) sendReport(report);
    return true;   // closed without an answer = not sent
}
std::string resolveReport(const std::string& name) {
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos || name.find('\\') != std::string::npos) return "";
    std::string path = crash::dir() + "/" + name;
    struct stat st;
    return (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode)) ? path : "";
}
}  // namespace bg
