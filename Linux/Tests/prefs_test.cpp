// Settings file and the per-app lists (Linux/ibus/Prefs.cpp, AppList.h), without IBus: a temporary config folder.
#include "Prefs.h"
#include "AppList.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>
#include <map>
#include <ctime>
#include <sys/resource.h>
#include <unistd.h>
using namespace lightkey;
static int fails = 0, total = 0;
static void expect(const char* name, bool ok) { total++; if (!ok) fails++; printf("%s %s\n", ok ? "ok  " : "FAIL", name); }
static std::string day(int ago) { time_t n = time(nullptr); struct tm t; localtime_r(&n, &t); t.tm_mday -= ago; t.tm_hour = 12; t.tm_min = t.tm_sec = 0; t.tm_isdst = -1; mktime(&t); char b[16]; strftime(b, sizeof b, "%Y-%m-%d", &t); return b; }
// the typing log window's sums (Linux/settings/Settings.cpp statSum), over the keys given or the ones Prefs has
static int statSumOf(const std::map<std::string, int>& kv, int days, const char* name) {
    time_t now = time(nullptr); int total = 0;
    for (auto& [k, v] : kv) {
        if (k.rfind("TLStat_", 0) != 0 || k.size() < 19) continue;
        std::string d = k.substr(7, 10), n = k.substr(18); if (n != name) continue;
        if (days > 0) { if (d == "0000-00-00") continue; struct tm t = {}; strptime(d.c_str(), "%Y-%m-%d", &t); if (difftime(now, mktime(&t)) > (double)days * 86400) continue; }
        total += v;
    }
    return total;
}
static std::map<std::string, int> prefsStats() { std::map<std::string, int> m; for (auto& k : prefs::keys()) if (k.rfind("TLStat_", 0) == 0) m[k] = prefs::getInt(k.c_str(), 0); return m; }
static std::string slurp(const std::string& p) { std::ifstream f(p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }

int main() {
    char dir[] = "/tmp/lightkey-prefs-test-XXXXXX"; if (!mkdtemp(dir)) return 1;
    setenv("XDG_CONFIG_HOME", dir, 1); setenv("XDG_DATA_HOME", dir, 1);
    std::string cfg = std::string(dir) + "/lightkey"; std::string mk = "mkdir -p " + cfg; if (system(mk.c_str())) return 1;
    // a file another JSON writer saved (Python escapes non-ASCII as \uXXXX, emoji as a surrogate pair)
    { std::ofstream f(cfg + "/settings.json"); f << "{\"EmojiRecents\": \"\\ud83d\\udc0e=1.0000|caf\\u00e9=2\", \"ExcludedApps\": \"TeamViewer|org.remmina.Remmina\"}\n"; }
    prefs::reload();
    expect("\\u escapes read as UTF-8 (surrogate pairs joined)", prefs::getString("EmojiRecents", "") == "🐎=1.0000|café=2");
    auto ex = apps::excluded();
    expect("excluded apps from the file", ex.size() == 2 && ex[0] == "TeamViewer");
    expect("an excluded app matches its class, any case", apps::isExcluded(ex, "teamviewer", ""));
    expect("a reverse-DNS name matches GTK's class (Remmina)", apps::isExcluded(ex, "Remmina", "remmina"));
    expect("another app isn't excluded", !apps::isExcluded(ex, "Gedit", "gedit"));
    expect("an app Wayland gives no name for isn't excluded", !apps::isExcluded(ex, "", ""));
    prefs::remove("ExcludedApps");
    expect("no list: the defaults (remote desktop apps)", apps::isExcluded(apps::excluded(), "Anydesk", "anydesk"));
    apps::setExcluded({});
    expect("an emptied list stays empty", apps::excluded().empty());
    expect("auto switch per app: none chosen", apps::autoSwitchChoice("Gedit") == -1);
    apps::setAutoSwitchChoice("Gedit", 0, 1);
    expect("auto switch per app: off for one app", apps::autoSwitchChoice("gedit") == 0 && apps::autoSwitchChoice("Firefox") == -1);
    apps::setAutoSwitchChoice("Gedit", 1, 1);
    expect("a choice equal to the setting for every app isn't kept", apps::autoSwitchChoice("Gedit") == -1 && prefs::getString("AutoSwitchPerApp", "x").empty());
    apps::setAutoSwitchChoice("Gedit", 1, 0);
    expect("on for one app while off for every app", apps::autoSwitchChoice("Gedit") == 1);
    expect("emoji survive a write and a read", (prefs::setString("EmojiFrequent", "1;🐴 ☕;🐴=0"), prefs::reload(), prefs::getString("EmojiFrequent", "") == "1;🐴 ☕;🐴=0"));

    // a write re-reads the file only when someone else changed it, and then keeps that writer's keys
    prefs::setInt("A", 1); prefs::setInt("B", 2);
    expect("writes in a row keep each other", prefs::getInt("A", 0) == 1 && prefs::getInt("B", 0) == 2 && slurp(cfg + "/settings.json").find("\"A\": 1") != std::string::npos);
    {   // another process saves (temp file + rename, like lightkey-settings), without our last change seen by us
        std::string s = slurp(cfg + "/settings.json"); size_t p = s.rfind('}'); s.insert(p, ",\n\"Other\": 7\n");
        { std::ofstream f(cfg + "/settings.json.tmpX"); f << s; } rename((cfg + "/settings.json.tmpX").c_str(), (cfg + "/settings.json").c_str());
    }
    prefs::setInt("C", 3);
    expect("another writer's key survives our next write", slurp(cfg + "/settings.json").find("\"Other\": 7") != std::string::npos && prefs::getInt("Other", 0) == 7 && prefs::getInt("A", 0) == 1);
    { std::ofstream f(cfg + "/settings.json"); f << "{\"A\": 5, \"Other\": 8, \"InPlace\": 1}\n"; }   // written in place (a script)
    prefs::setInt("D", 4);
    expect("a file rewritten in place is read before our write", prefs::getInt("A", 0) == 5 && prefs::getInt("InPlace", 0) == 1 && slurp(cfg + "/settings.json").find("\"InPlace\": 1") != std::string::npos);
    expect("reloadIfChanged: nothing new after our own write", !prefs::reloadIfChanged());
    { std::ofstream f(cfg + "/settings.json"); f << "{\"A\": 6, \"Longer\": 123456}\n"; }
    expect("reloadIfChanged: reads another writer's change", prefs::reloadIfChanged() && prefs::getInt("A", 0) == 6 && !prefs::reloadIfChanged());
    ::remove((cfg + "/settings.json").c_str());
    prefs::setInt("E", 1);
    expect("a deleted file starts over", !prefs::has("A") && prefs::getInt("E", 0) == 1);

    // typing stats: days older than 8 days are added into TLStat_0000-00-00_<name>; the window's three columns stay the same
    std::map<std::string, int> raw = {
        {"TLStat_" + day(0) + "_words_vi", 10}, {"TLStat_" + day(1) + "_words_vi", 20}, {"TLStat_" + day(6) + "_words_vi", 30},
        {"TLStat_" + day(7) + "_words_vi", 40}, {"TLStat_" + day(8) + "_words_vi", 50}, {"TLStat_" + day(9) + "_words_vi", 60},
        {"TLStat_" + day(40) + "_words_vi", 70}, {"TLStat_" + day(400) + "_words_vi", 80}, {"TLStat_" + day(9) + "_manual", 3},
        {"TLStat_" + day(2) + "_manual", 4}, {"TLStat_" + day(30) + "_auto_double_key", 5}};
    {
        std::string dataDir = std::string(dir) + "/lightkey"; std::ofstream f(dataDir + "/stats.json"); f << "{\n"; bool first = true;
        for (auto& [k, v] : raw) { f << (first ? "" : ",\n") << "\"" << k << "\": " << v; first = false; } f << "\n}\n";
    }
    auto folded = prefsStats();
    bool same = true;
    for (const char* n : {"words_vi", "manual", "auto_double_key", "undo"}) for (int d : {1, 7, 0}) if (statSumOf(raw, d, n) != statSumOf(folded, d, n)) { same = false; printf("     %s %d: %d -> %d\n", n, d, statSumOf(raw, d, n), statSumOf(folded, d, n)); }
    expect("folded stats: today, 7 days and all unchanged", same);
    expect("folded stats: old days in one bucket", folded.count("TLStat_0000-00-00_words_vi") && folded["TLStat_0000-00-00_words_vi"] == 60 + 70 + 80
        && folded["TLStat_0000-00-00_manual"] == 3 && folded["TLStat_0000-00-00_auto_double_key"] == 5 && !folded.count("TLStat_" + day(400) + "_words_vi"));
    expect("folded stats: the last 9 days kept as days", folded.count("TLStat_" + day(8) + "_words_vi") && folded.count("TLStat_" + day(7) + "_words_vi") && folded.count("TLStat_" + day(0) + "_words_vi"));
    std::string statsFile = std::string(dir) + "/lightkey/stats.json";
    prefs::flushStats();
    expect("folded stats are written by the next flush", slurp(statsFile).find(day(400)) == std::string::npos && slurp(statsFile).find("TLStat_0000-00-00_words_vi\": 210") != std::string::npos);
    prefs::setInt(("TLStat_" + day(0) + "_words_vi").c_str(), 11); prefs::flushStats(); prefs::reload();
    auto again = prefsStats();
    expect("a second fold adds nothing twice", again["TLStat_0000-00-00_words_vi"] == 210 && again["TLStat_" + day(0) + "_words_vi"] == 11 && statSumOf(again, 0, "words_vi") == statSumOf(raw, 0, "words_vi") + 1);

    // failed open (EMFILE) does not clear _v or cache the stamp: recovery reloads and keeps existing settings
    prefs::setInt("Keep1", 111); prefs::setInt("Keep2", 222);
    {
        struct rlimit orig = {}, zero = {};
        if (getrlimit(RLIMIT_NOFILE, &orig) == 0) {
            zero = orig; zero.rlim_cur = 0;
            if (setrlimit(RLIMIT_NOFILE, &zero) == 0) {
                prefs::reload();   // fopen fails with EMFILE while stat() still succeeds
                setrlimit(RLIMIT_NOFILE, &orig);
                expect("EMFILE reload preserves in-memory settings", prefs::getInt("Keep1", 0) == 111 && prefs::getInt("Keep2", 0) == 222);
                // another process modifies the file with same or different content; invalidated stamp forces reload
                expect("EMFILE invalidates cached stamp so reloadIfChanged recovers", prefs::reloadIfChanged());
                // repeat EMFILE and then immediately write a new key without explicit reloadIfChanged
                setrlimit(RLIMIT_NOFILE, &zero);
                prefs::reload();
                setrlimit(RLIMIT_NOFILE, &orig);
                prefs::setInt("Keep3", 333);
                std::string disk = slurp(cfg + "/settings.json");
                expect("write after EMFILE recovery keeps existing settings", disk.find("\"Keep1\": 111") != std::string::npos && disk.find("\"Keep2\": 222") != std::string::npos && disk.find("\"Keep3\": 333") != std::string::npos);
            }
        }
    }

    // external clear of stats.json (Settings click "Xoá") is honored even when engine had folded an older snapshot
    {
        std::string tmp = statsFile + ".ext";
        { std::ofstream f(tmp); f << "{\n\"TLStat_" << day(30) << "_words_vi\": 500,\n\"TLStat_" << day(0) << "_words_vi\": 20\n}\n"; }
        rename(tmp.c_str(), statsFile.c_str());
        prefs::reload();   // loads and folds day(30) in memory (_statsFolded=true, nobody typed)
        // simulate Settings clearing stats.json on disk before clear-log arrives
        { std::ofstream f(tmp); f << "{\n\n}\n"; }
        rename(tmp.c_str(), statsFile.c_str());
        prefs::flushStats();
        expect("flush after external clear does not resurrect clean folded stats", slurp(statsFile).find("TLStat_") == std::string::npos && prefsStats().empty());
    }
    // external clear while engine also has a new increment: only the new increment is written, old totals stay gone
    {
        std::string tmp = statsFile + ".ext";
        { std::ofstream f(tmp); f << "{\n\"TLStat_" << day(30) << "_words_vi\": 500,\n\"TLStat_" << day(0) << "_words_vi\": 20\n}\n"; }
        rename(tmp.c_str(), statsFile.c_str());
        prefs::reload();
        std::string todayK = "TLStat_" + day(0) + "_words_vi";
        prefs::setInt(todayK.c_str(), prefs::getInt(todayK.c_str(), 0) + 1);   // +1 delta
        { std::ofstream f(tmp); f << "{\n\n}\n"; }
        rename(tmp.c_str(), statsFile.c_str());
        prefs::flushStats();
        std::string after = slurp(statsFile);
        expect("flush after external clear with new word does not resurrect old totals", after.find("0000-00-00") == std::string::npos && prefs::getInt(todayK.c_str(), 0) == 1);
    }

    std::string rm = "rm -rf " + std::string(dir); if (system(rm.c_str())) {}
    printf("%d/%d passed\n", total - fails, total);
    return fails ? 1 : 0;
}
