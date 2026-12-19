#include "Prefs.h"
#include <map>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <sys/stat.h>
#include <mutex>
#include <cstring>
#include <cstdio>
#include <cerrno>
#include <climits>
#include <ctime>
#include <unistd.h>
namespace lightkey { namespace prefs {
static std::map<std::string, std::string> _v;   // settings.json: raw JSON value text: "123" or "\"str\""
static std::map<std::string, std::string> _st;  // stats.json (TLStat_* counters): written only by the engine
static bool isStat(const char* k) { return strncmp(k, "TLStat_", 7) == 0; }
static std::string statsPath() { return dataDir() + "/stats.json"; }
static bool _loaded = false; static bool _statsLoaded = false; static std::mutex _m;
static std::string env(const char* n, const std::string& d) { const char* e = getenv(n); return e && *e ? e : d; }
std::string configDir() { return env("XDG_CONFIG_HOME", env("HOME", "/tmp") + "/.config") + "/lightkey"; }
std::string dataDir() { return env("XDG_DATA_HOME", env("HOME", "/tmp") + "/.local/share") + "/lightkey"; }
std::string settingsPath() { return configDir() + "/settings.json"; }
static void mkdirp(const std::string& p) { std::string cur; for (size_t i = 1; i <= p.size(); i++) if (i == p.size() || p[i] == '/') { cur = p.substr(0, i); mkdir(cur.c_str(), 0700); } }
static std::string jstr(const std::string& s) { std::string o = "\""; for (unsigned char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if (c < 0x20) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; } else o += c; } return o + "\""; }
static void utf8Append(std::string& o, unsigned long c) {
    if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
    else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 0x3F)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
}
static std::string unjstr(const std::string& t) {   // t includes the quotes
    std::string o;
    for (size_t i = 1; i + 1 < t.size(); i++) {
        char c = t[i]; if (c != '\\' || i + 2 >= t.size()) { o += c; continue; }
        char d = t[++i];
        if (d == 'n') o += '\n'; else if (d == 't') o += '\t';
        else if (d == 'u' && i + 4 < t.size()) {   // \uXXXX as any JSON writer may put it (Python escapes non-ASCII): UTF-8, surrogate pairs joined
            unsigned long u = strtoul(t.substr(i + 1, 4).c_str(), nullptr, 16); i += 4;
            if (u >= 0xD800 && u < 0xDC00 && i + 6 < t.size() && t[i + 1] == '\\' && t[i + 2] == 'u') {
                unsigned long lo = strtoul(t.substr(i + 3, 4).c_str(), nullptr, 16);
                if (lo >= 0xDC00 && lo < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00); i += 6; }
            }
            utf8Append(o, u);
        } else o += d;
    }
    return o;
}
// settings.json as this process last read or wrote it. Both writers replace the file (temp file + rename), so another
// write shows as another inode/size/mtime: a write re-reads the file only when it changed since, not on every write.
struct Stamp { bool valid = false, exists = false; dev_t dev = 0; ino_t ino = 0; off_t size = 0; time_t sec = 0; long ns = 0; };
static Stamp _seen;   // invalid: unknown, re-read before the next write
static Stamp stampOf(const std::string& path) {
    Stamp s; struct stat st;
    if (stat(path.c_str(), &st) == 0) { s.valid = true; s.exists = true; s.dev = st.st_dev; s.ino = st.st_ino; s.size = st.st_size; s.sec = st.st_mtime; s.ns = st.st_mtim.tv_nsec; }
    else if (errno == ENOENT || errno == ENOTDIR) { s.valid = true; s.exists = false; }
    return s;   // other stat() errors leave valid=false so callers don't trust the stamp
}
static bool sameStamp(const Stamp& a, const Stamp& b) {
    return a.valid && b.valid && a.exists == b.exists && (!a.exists || (a.dev == b.dev && a.ino == b.ino && a.size == b.size && a.sec == b.sec && a.ns == b.ns));
}
static bool loadInto(std::map<std::string, std::string>& m, const std::string& path, bool* missing = nullptr);
// stamped before reading: a file replaced in between gets a newer stamp than the one kept, so it is read again.
// A transient open/read error (EMFILE, EACCES, ...) returns false, preserves _v, and leaves _seen invalid.
static void loadSettings() {
    Stamp before = stampOf(settingsPath());
    bool missing = false;
    if (loadInto(_v, settingsPath(), &missing)) {
        if (missing) { _seen = Stamp(); _seen.valid = true; _seen.exists = false; }
        else _seen = before.exists ? before : Stamp();
    } else {
        _seen = Stamp();
    }
}
static void load() { _loaded = true; loadSettings(); }

// Typing stats: TLStat_<YYYY-MM-DD>_<name> counters pile up a key per day and counter while the typing log is on. The
// log window shows today, 7 days and everything (statSum in Settings.cpp); a day older than 8 days only counts in
// "Tất cả", so its counters are added into TLStat_0000-00-00_<name>, a day statSum keeps out of the other two. Done in
// memory whenever stats.json is read; the engine's next flushStats() writes it (the settings app never writes stats),
// but only if stats.json wasn't cleared or modified on disk in the meantime.
static const char* kOldDay = "0000-00-00";
static bool _statsFolded = false;   // folded in memory, not written yet
static Stamp _statsSeen;            // stamp of stats.json when last loaded or written by this process
static std::map<std::string, long long> _statsDelta;   // un-flushed increments added by this process
static bool isStatDay(const std::string& k) {   // TLStat_2025-01-31_words_vi
    if (k.size() < 19 || k.compare(0, 7, "TLStat_") != 0 || k[17] != '_') return false;
    for (int i = 7; i < 17; i++) if (i == 11 || i == 14 ? k[i] != '-' : (k[i] < '0' || k[i] > '9')) return false;
    return true;
}
static bool foldOldStats(std::map<std::string, std::string>& m) {
    time_t now = time(nullptr); struct tm t; localtime_r(&now, &t);
    t.tm_mday -= 8; t.tm_hour = 12; t.tm_min = t.tm_sec = 0; t.tm_isdst = -1; mktime(&t);   // the calendar day 8 days ago (mktime normalizes)
    char cut[16]; if (!strftime(cut, sizeof cut, "%Y-%m-%d", &t)) return false;
    std::map<std::string, long long> add;
    for (auto it = m.begin(); it != m.end();) {
        const std::string& k = it->first;
        if (!isStatDay(k) || k.compare(7, 10, kOldDay) == 0 || k.compare(7, 10, cut) >= 0 || it->second.empty() || it->second[0] == '"') { ++it; continue; }
        add[k.substr(18)] += atoll(it->second.c_str()); it = m.erase(it);
    }
    for (auto& a : add) {
        std::string key = std::string("TLStat_") + kOldDay + "_" + a.first; auto f = m.find(key);
        long long v = a.second + (f != m.end() && !f->second.empty() && f->second[0] != '"' ? atoll(f->second.c_str()) : 0);
        m[key] = std::to_string(v > INT_MAX ? INT_MAX : v < INT_MIN ? INT_MIN : v);   // read back with getInt
    }
    return !add.empty();
}
static void loadStats() {
    Stamp before = stampOf(statsPath());
    bool missing = false;
    if (loadInto(_st, statsPath(), &missing)) {
        if (missing) { _statsSeen = Stamp(); _statsSeen.valid = true; _statsSeen.exists = false; }
        else _statsSeen = before.exists ? before : Stamp();
        _statsFolded = foldOldStats(_st);
    } else {
        _statsSeen = Stamp();
    }
}
static void ensureStats() { if (!_statsLoaded) { _statsLoaded = true; loadStats(); } }
/// False when the file is half-written or cannot be opened/read (what we have is kept; only ENOENT/ENOTDIR clears m).
static bool loadInto(std::map<std::string, std::string>& m, const std::string& path, bool* missing) {
    if (missing) *missing = false;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        if (errno == ENOENT || errno == ENOTDIR) { m.clear(); if (missing) *missing = true; return true; }
        return false;   // EMFILE, EACCES, etc.: preserve m and let callers invalidate the cached stamp
    }
    std::string s; char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    bool ioErr = ferror(f) != 0;
    fclose(f);
    if (ioErr) return false;
    size_t i = s.find('{'); if (i == std::string::npos || s.find('}') == std::string::npos) return false;   // half-written: keep what we have
    m.clear(); i++;
    while (i < s.size()) {
        while (i < s.size() && (isspace((unsigned char)s[i]) || s[i] == ',')) i++;
        if (i >= s.size() || s[i] == '}') break;
        if (s[i] != '"') break;
        size_t e = i + 1; while (e < s.size() && s[e] != '"') { if (s[e] == '\\') e++; e++; }
        std::string key = unjstr(s.substr(i, e - i + 1)); i = e + 1;
        while (i < s.size() && (isspace((unsigned char)s[i]) || s[i] == ':')) i++;
        std::string val;
        if (s[i] == '"') { e = i + 1; while (e < s.size() && s[e] != '"') { if (s[e] == '\\') e++; e++; } val = s.substr(i, e - i + 1); i = e + 1; }
        else { e = i; while (e < s.size() && s[e] != ',' && s[e] != '}' && !isspace((unsigned char)s[e])) e++; val = s.substr(i, e - i); i = e; }
        m[key] = val;
    }
    return true;
}
static bool saveMap(const std::map<std::string, std::string>& m, const std::string& path, Stamp* stamp = nullptr) {
    std::string tmp = path + ".tmp" + std::to_string(getpid());   // the engine and lightkey-settings both save: one temp file each
    std::ofstream f(tmp); f << "{\n"; bool first = true; for (auto& kv : m) { f << (first ? "" : ",\n") << jstr(kv.first) << ": " << kv.second; first = false; } f << "\n}\n"; f.close();
    if (stamp) *stamp = stampOf(tmp);   // before the rename: after it, the file may already be another writer's
    if (f && rename(tmp.c_str(), path.c_str()) == 0) return true;
    ::remove(tmp.c_str());   // a failed write (disk full) keeps the good file
    if (stamp) *stamp = Stamp();
    return false;
}
static time_t _ownSec = 0; static long _ownNs = 0;
static void noteOwnWrite() { struct stat st; if (stat(settingsPath().c_str(), &st) == 0) { _ownSec = st.st_mtime; _ownNs = st.st_mtim.tv_nsec; } }
static void save() { mkdirp(configDir()); Stamp s; saveMap(_v, settingsPath(), &s); _seen = s; noteOwnWrite(); }   // a failed save: re-read before the next write, as before
bool changedByOthers() { struct stat st; if (stat(settingsPath().c_str(), &st) != 0) return false; return st.st_mtime != _ownSec || st.st_mtim.tv_nsec != _ownNs; }
std::string commandPath() { return configDir() + "/command"; }
void sendCommand(const std::string& cmd) { mkdirp(configDir()); std::string tmp = commandPath() + ".tmp"; { std::ofstream f(tmp); f << cmd << "\n"; } rename(tmp.c_str(), commandPath().c_str()); }
static bool saveStats() {
    mkdirp(dataDir());
    Stamp s;
    if (!saveMap(_st, statsPath(), &s)) return false;
    _statsSeen = s;
    return true;
}
// a counter goes up on every word typed: written by flushStats() on the engine's flush timer, not in the key callback
static bool _statsDirty = false;
void clearStats() { std::lock_guard<std::mutex> g(_m); _statsLoaded = true; _st.clear(); _statsDelta.clear(); _statsFolded = false; _statsDirty = !saveStats(); }
void flushStats() {   // a failed write is retried on the next flush
    std::lock_guard<std::mutex> g(_m);
    if (!_statsDirty && !_statsFolded) return;
    Stamp cur = stampOf(statsPath());
    if (!sameStamp(_statsSeen, cur)) {
        // stats.json changed on disk (e.g. Settings cleared it): reload instead of overwriting with an old snapshot,
        // and apply only this process's un-flushed increments (none if nobody typed since load).
        std::map<std::string, std::string> fresh;
        bool missing = false;
        if (!loadInto(fresh, statsPath(), &missing)) return;
        _st.swap(fresh);
        if (missing) { _statsSeen = Stamp(); _statsSeen.valid = true; _statsSeen.exists = false; }
        else _statsSeen = cur.exists ? cur : Stamp();
        if (_statsDelta.empty()) {
            _statsFolded = foldOldStats(_st);
            _statsDirty = false;
            if (!_statsFolded) return;
        } else {
            for (auto& d : _statsDelta) {
                auto it = _st.find(d.first);
                long long curV = (it != _st.end() && !it->second.empty() && it->second[0] != '"') ? atoll(it->second.c_str()) : 0;
                long long nextV = curV + d.second;
                if (nextV > INT_MAX) nextV = INT_MAX; else if (nextV < INT_MIN) nextV = INT_MIN;
                _st[d.first] = std::to_string(nextV);
            }
        }
    }
    foldOldStats(_st);   // the engine can run for weeks: days that got old since stats.json was read
    if (saveStats()) { _statsDirty = _statsFolded = false; _statsDelta.clear(); }
}
/// Before changing a key: re-read the file if another writer changed it since, so its keys survive.
static std::map<std::string, std::string>& mapFor(const char* key, bool forWrite) { if (isStat(key)) { ensureStats(); return _st; } if (forWrite && !sameStamp(_seen, stampOf(settingsPath()))) loadSettings(); return _v; }
static void ensure() { if (!_loaded) load(); }
void reload() {   // after a change from the settings app or the panel menu
    std::lock_guard<std::mutex> g(_m);
    _loaded = true;
    loadSettings();
    if (_statsLoaded && !_statsDirty) loadStats();   // counters not written yet stay until flushStats() writes them
}
bool reloadIfChanged() {
    std::lock_guard<std::mutex> g(_m);
    if (_loaded && sameStamp(_seen, stampOf(settingsPath()))) return false;
    _loaded = true; loadSettings(); return true;
}
int getInt(const char* key, int fallback) { std::lock_guard<std::mutex> g(_m); ensure(); auto& m = mapFor(key, false); auto it = m.find(key); if (it == m.end() || it->second.empty() || it->second[0] == '"') return fallback; return atoi(it->second.c_str()); }
void setInt(const char* key, int value) {
    std::lock_guard<std::mutex> g(_m); ensure(); auto& m = mapFor(key, true);
    if (isStat(key)) {
        auto it = m.find(key);
        long long prev = (it != m.end() && !it->second.empty() && it->second[0] != '"') ? atoll(it->second.c_str()) : 0;
        _statsDelta[key] += (long long)value - prev;
        m[key] = std::to_string(value);
        _statsDirty = true;
    } else {
        m[key] = std::to_string(value);
        save();
    }
}
std::string getString(const char* key, const std::string& fallback) { std::lock_guard<std::mutex> g(_m); ensure(); auto& m = mapFor(key, false); auto it = m.find(key); if (it == m.end() || it->second.empty() || it->second[0] != '"') return fallback; return unjstr(it->second); }
void setString(const char* key, const std::string& value) { std::lock_guard<std::mutex> g(_m); ensure(); auto& m = mapFor(key, true); m[key] = jstr(value); if (isStat(key)) _statsDirty = true; else save(); }
static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::vector<unsigned char> getBinary(const char* key) {
    std::string s = getString(key, ""); std::vector<unsigned char> out; int val = 0, bits = -8;
    for (char c : s) { const char* p = strchr(B64, c); if (!p || c == 0) continue; val = (val << 6) | (int)(p - B64); bits += 6; if (bits >= 0) { out.push_back((unsigned char)((val >> bits) & 0xFF)); bits -= 8; } }
    return out;
}
void setBinary(const char* key, const unsigned char* d, size_t n) {
    std::string o; int val = 0, bits = -6;
    for (size_t i = 0; i < n; i++) { val = (val << 8) | d[i]; bits += 8; while (bits >= 0) { o += B64[(val >> bits) & 63]; bits -= 6; } }
    if (bits > -6) o += B64[((val << 8) >> (bits + 8)) & 63]; while (o.size() % 4) o += '=';
    setString(key, o);
}
bool has(const char* key) { std::lock_guard<std::mutex> g(_m); ensure(); return mapFor(key, false).count(key) != 0; }
void remove(const char* key) { std::lock_guard<std::mutex> g(_m); ensure(); auto& m = mapFor(key, true); if (m.erase(key)) { if (isStat(key)) { _statsDelta.erase(key); _statsDirty = !saveStats(); } else save(); } }
std::vector<std::string> keys() { std::lock_guard<std::mutex> g(_m); ensure(); ensureStats(); std::vector<std::string> k; for (auto& kv : _v) k.push_back(kv.first); for (auto& kv : _st) k.push_back(kv.first); return k; }
}}
