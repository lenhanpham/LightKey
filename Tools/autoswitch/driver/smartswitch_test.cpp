// Per-app / per-site language memory (Engine/SmartSwitchKey.cpp): the saved bytes, the cap and what gets forgotten.
// build: c++ -std=c++17 -O2 -I../../../Engine -I../../../Engine/platforms smartswitch_test.cpp ../../../Engine/SmartSwitchKey.cpp
#include "SmartSwitchKey.h"
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void put(vector<Byte>& b, const string& k, int v) { b.push_back((Byte)k.size()); b.insert(b.end(), k.begin(), k.end()); b.push_back((Byte)v); }
static vector<Byte> blob(const vector<pair<string, int>>& entries, int count = -1) {
    vector<Byte> b; unsigned c = count < 0 ? (unsigned)entries.size() : (unsigned)count;
    b.push_back((Byte)c); b.push_back((Byte)(c >> 8));
    for (auto& e : entries) put(b, e.first, e.second);
    return b;
}
static vector<pair<string, int>> parse(const vector<Byte>& b) {
    vector<pair<string, int>> r; size_t c = 2;
    while (c < b.size()) { size_t n = b[c++]; r.push_back({string((const char*)&b[c], n), (int)(signed char)b[c + n]}); c += n + 1; }
    return r;
}
static vector<Byte> save() { vector<Byte> b; getSmartSwitchKeySaveData(b); return b; }
static unsigned count(const vector<Byte>& b) { return b.size() >= 2 ? b[0] | (b[1] << 8) : 0; }

int main() {
    // 1. data from an older build (sorted by key) comes back byte for byte
    {
        vector<pair<string, int>> e = {{"chrome.exe", 1}, {"chrome.exe|github.com", 0}, {"code.exe", 0}, {"notepad.exe", 1}};
        vector<Byte> in = blob(e); initSmartSwitchKey(in.data(), (int)in.size());
        CHECK(save() == in);
        CHECK(getAppInputMethodStatus("code.exe", 1) == 0);
        CHECK(getAppInputMethodStatus("notepad.exe", 0) == 1);
        CHECK(getAppInputMethodStatus("chrome.exe|github.com", 1) == 0);
    }
    // 2. unknown key: -1, and it is remembered with the current language; set changes it
    {
        initSmartSwitchKey(nullptr, 0);
        CHECK(getAppInputMethodStatus("a.exe", 1) == -1);
        CHECK(getAppInputMethodStatus("b.exe", 0) == -1);
        CHECK(getAppInputMethodStatus("a.exe", 0) == 1);
        setAppInputMethodStatus("b.exe", 1);
        CHECK(getAppInputMethodStatus("a.exe", 0) == 1);
        CHECK(getAppInputMethodStatus("b.exe", 0) == 1);
        setAppInputMethodStatus("c.exe", 0);
        CHECK(getAppInputMethodStatus("c.exe", 1) == 0);
        auto p = parse(save());   // least recently used first: a (read), b (read), c (set+read)
        CHECK(p.size() == 3 && p[0].first == "a.exe" && p[1].first == "b.exe" && p[2].first == "c.exe");
        vector<Byte> again = save(); initSmartSwitchKey(again.data(), (int)again.size());
        CHECK(save() == again);   // the order of use survives a restart
    }
    // 3. a key saved twice keeps the last value (as the std::map did)
    {
        vector<Byte> in = blob({{"x.exe", 0}, {"y.exe", 1}, {"x.exe", 1}}); initSmartSwitchKey(in.data(), (int)in.size());
        CHECK(getAppInputMethodStatus("x.exe", 0) == 1);
        CHECK(parse(save()).size() == 2);
    }
    // 4. the cap: at most 4000 entries; the one used longest ago goes first
    {
        initSmartSwitchKey(nullptr, 0);
        for (int i = 0; i < 4000; i++) setAppInputMethodStatus("app" + to_string(i), i & 1);
        CHECK(count(save()) == 4000);
        CHECK(getAppInputMethodStatus("app0", 1) == 0);   // app0 used again: app1 is now the oldest
        setAppInputMethodStatus("new.exe", 1);
        auto p = parse(save());
        CHECK(p.size() == 4000);
        bool has0 = false, has1 = false, hasNew = false;
        for (auto& e : p) { has0 |= e.first == "app0"; has1 |= e.first == "app1"; hasNew |= e.first == "new.exe"; }
        CHECK(has0 && !has1 && hasNew);
        CHECK(getAppInputMethodStatus("app2", 0) == 0 && getAppInputMethodStatus("app3", 0) == 1);
    }
    // 5. an older build wrapped the 16-bit count past 65,535 entries (it still wrote every entry): read them all,
    //    keep 4000, per-app entries before per-site ones, and save a count that is right
    {
        vector<pair<string, int>> e;
        for (int i = 0; i < 70000; i++) e.push_back({"chrome.exe|site" + to_string(i) + ".com", i & 1});
        e.push_back({"word.exe", 1});
        vector<Byte> in = blob(e, (int)(e.size() & 0xFFFF)); initSmartSwitchKey(in.data(), (int)in.size());
        vector<Byte> out = save(); auto p = parse(out);
        CHECK(count(out) == 4000 && p.size() == 4000);
        CHECK(getAppInputMethodStatus("word.exe", 0) == 1);
        CHECK(getAppInputMethodStatus("chrome.exe|site69999.com", 0) == 1);   // the newest sites stay
        CHECK(getAppInputMethodStatus("chrome.exe|site0.com", 1) == -1);      // the oldest are forgotten
    }
    // 6. a key longer than 255 bytes can't be saved (one-byte length): skipped, the rest stays readable
    {
        initSmartSwitchKey(nullptr, 0);
        setAppInputMethodStatus(string(300, 'k'), 1); setAppInputMethodStatus("ok.exe", 0);
        vector<Byte> out = save(); auto p = parse(out);
        CHECK(count(out) == 1 && p.size() == 1 && p[0].first == "ok.exe");
    }
    // 7. truncated data: no read past the end
    {
        vector<Byte> in = blob({{"a.exe", 1}, {"bbbbbbbb.exe", 0}}); in.resize(in.size() - 4);
        initSmartSwitchKey(in.data(), (int)in.size());
        CHECK(parse(save()).size() == 1);
    }
    // 8. lookup-only recency marks dirty so a clean restart persists the new eviction rank
    {
        initSmartSwitchKey(nullptr, 0);
        for (int i = 0; i < 4000; i++) setAppInputMethodStatus("app" + to_string(i), i & 1);
        vector<Byte> initial = save();
        CHECK(!isSmartSwitchKeyDirty());
        initSmartSwitchKey(initial.data(), (int)initial.size());
        CHECK(!isSmartSwitchKeyDirty());
        // looking up the already-most-recent entry does not change order
        CHECK(getAppInputMethodStatus("app3999", 1) == 1);
        CHECK(!isSmartSwitchKeyDirty());
        // looking up the oldest entry (with its already-active language) marks dirty
        CHECK(getAppInputMethodStatus("app0", 0) == 0);
        CHECK(isSmartSwitchKeyDirty());
        // clean exit saves when dirty, restart loads the updated order, next insert evicts app1 (not app0)
        vector<Byte> saved = save();
        CHECK(!isSmartSwitchKeyDirty());
        initSmartSwitchKey(saved.data(), (int)saved.size());
        setAppInputMethodStatus("brandnew.exe", 1);
        auto p = parse(save());
        bool has0 = false, has1 = false;
        for (auto& e : p) { has0 |= e.first == "app0"; has1 |= e.first == "app1"; }
        CHECK(has0 && !has1);
    }
    printf(fails ? "smart switch memory: %d FAILED\n" : "smart switch memory: ok\n", fails);
    return fails ? 1 : 0;
}
