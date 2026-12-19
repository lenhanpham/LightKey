//
//  SmartSwitchKey.cpp
//  LightKey (based on OpenKey)
//
//  Created by Tuyen on 8/13/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#include "SmartSwitchKey.h"
#include <algorithm>
#include <utility>
#include <vector>
#include <cstring>

// The language remembered per app ("app") and per website ("app|host"). Every app or site seen gets an entry, so the
// table grows with browsing: it is capped at kSmartSwitchMaxEntries, and past that the entry used longest ago is
// forgotten. A sorted vector (binary search) instead of a std::map: about half the memory per entry, no tree nodes.
// The saved data is the same format as before (a 16-bit count, then length, bytes, value for each entry), listed from
// the least to the most recently used, so the order survives a restart and older builds still read it.
struct SmartSwitchEntry {
    string key;
    Int8 value;
    Uint32 used;   // _clock when it was last looked up or set: the lowest goes first when the table is full
};
static const size_t kSmartSwitchMaxEntries = 4000;   // also keeps the 16-bit saved count far from wrapping
static vector<SmartSwitchEntry> _smartSwitchKeyData;   // sorted by key
static Uint32 _clock = 0;
static bool _dirty = false;   // entries or lookup-recency order changed since last load/save
static string _cacheKey = ""; //use cache for faster
static Int8 _cacheData = 0; //use cache for faster

static bool keyLess(const SmartSwitchEntry& e, const string& k) { return e.key < k; }

static vector<SmartSwitchEntry>::iterator findEntry(const string& key) {
    vector<SmartSwitchEntry>::iterator it = lower_bound(_smartSwitchKeyData.begin(), _smartSwitchKeyData.end(), key, keyLess);
    return (it != _smartSwitchKeyData.end() && it->key == key) ? it : _smartSwitchKeyData.end();
}

static Uint32 tick() {
    if (_clock == 0xFFFFFFFFu) {   // never in practice (one tick per app/site change); renumber in the same order
        vector<size_t> order(_smartSwitchKeyData.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = i;
        sort(order.begin(), order.end(), [](size_t a, size_t b) { return _smartSwitchKeyData[a].used < _smartSwitchKeyData[b].used; });
        for (size_t i = 0; i < order.size(); i++) _smartSwitchKeyData[order[i]].used = (Uint32)i + 1;
        _clock = (Uint32)order.size();
    }
    return ++_clock;
}

/// Drops the least recently used entries until the table fits. Per-app entries ("app", no '|') outlive per-site ones
/// only when `sitesFirst`: the data of older builds is sorted by key, not by use, so there the order says nothing.
static void trimToCap(bool sitesFirst) {
    if (_smartSwitchKeyData.size() <= kSmartSwitchMaxEntries) return;
    size_t drop = _smartSwitchKeyData.size() - kSmartSwitchMaxEntries;
    if (drop == 1 && !sitesFirst) {   // the usual case: one new entry over the cap, one oldest out
        vector<SmartSwitchEntry>::iterator oldest = _smartSwitchKeyData.begin();
        for (vector<SmartSwitchEntry>::iterator it = _smartSwitchKeyData.begin(); it != _smartSwitchKeyData.end(); ++it)
            if (it->used < oldest->used) oldest = it;
        _smartSwitchKeyData.erase(oldest);
        return;
    }
    vector<size_t> order(_smartSwitchKeyData.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = i;
    sort(order.begin(), order.end(), [sitesFirst](size_t a, size_t b) {
        const SmartSwitchEntry& x = _smartSwitchKeyData[a]; const SmartSwitchEntry& y = _smartSwitchKeyData[b];
        if (sitesFirst) {
            bool xs = x.key.find('|') != string::npos, ys = y.key.find('|') != string::npos;
            if (xs != ys) return xs;   // sites go before apps
        }
        return x.used < y.used;
    });
    vector<bool> gone(_smartSwitchKeyData.size(), false);
    for (size_t i = 0; i < drop; i++) gone[order[i]] = true;
    size_t w = 0;
    for (size_t r = 0; r < _smartSwitchKeyData.size(); r++)
        if (!gone[r]) { if (w != r) _smartSwitchKeyData[w] = std::move(_smartSwitchKeyData[r]); w++; }
    _smartSwitchKeyData.resize(w);
}

void initSmartSwitchKey(const Byte* pData, const int& size) {
    _smartSwitchKeyData.clear();
    _cacheKey.clear(); _cacheData = 0; _clock = 0; _dirty = false;
    if (pData == NULL) return;
    Uint16 count = 0;
    Uint32 cursor = 0;
    if (size >= 2) {
        memcpy(&count, pData + cursor, 2);
        cursor+=2;
    }
    // Read to the end of the data, not just `count` entries: an older build wrapped the 16-bit count past 65,535
    // entries while writing every entry, so the count can be short. Saved data never has anything after the entries.
    _smartSwitchKeyData.reserve(count);
    Uint8 bundleIdSize;
    Uint8 value;
    while (cursor < (Uint32)size) {
        bundleIdSize = pData[cursor++];
        if (cursor + bundleIdSize >= (Uint32)size) break; //truncated or corrupt (an older build wrapped keys > 255 bytes): don't read past the data
        SmartSwitchEntry e;
        e.key.assign((const char*)pData + cursor, bundleIdSize);
        cursor += bundleIdSize;
        value = pData[cursor++];
        e.value = (Int8)value;
        e.used = ++_clock;   // the saved order is the order of use (older builds: key order)
        _smartSwitchKeyData.push_back(std::move(e));
    }
    // sort by key; a key saved twice keeps its last value (what the old std::map did)
    stable_sort(_smartSwitchKeyData.begin(), _smartSwitchKeyData.end(),
                [](const SmartSwitchEntry& a, const SmartSwitchEntry& b) { return a.key < b.key; });
    size_t w = 0;
    for (size_t r = 0; r < _smartSwitchKeyData.size(); r++) {
        if (w > 0 && _smartSwitchKeyData[w - 1].key == _smartSwitchKeyData[r].key) { _smartSwitchKeyData[w - 1] = std::move(_smartSwitchKeyData[r]); continue; }
        if (w != r) _smartSwitchKeyData[w] = std::move(_smartSwitchKeyData[r]);
        w++;
    }
    _smartSwitchKeyData.resize(w);
    size_t beforeTrim = _smartSwitchKeyData.size();
    trimToCap(true);
    if (_smartSwitchKeyData.size() != beforeTrim) _dirty = true;
    if (_smartSwitchKeyData.capacity() > _smartSwitchKeyData.size() + 64) _smartSwitchKeyData.shrink_to_fit();
}

void getSmartSwitchKeySaveData(vector<Byte>& outData) {
    outData.clear();
    vector<size_t> order;   // least recently used first
    order.reserve(_smartSwitchKeyData.size());
    size_t bytes = 2;
    for (size_t i = 0; i < _smartSwitchKeyData.size(); i++) {
        if (_smartSwitchKeyData[i].key.length() > 255) continue; //the length is one byte: a longer key ("app|host") would break every entry after it
        order.push_back(i);
        bytes += 2 + _smartSwitchKeyData[i].key.length();
    }
    sort(order.begin(), order.end(), [](size_t a, size_t b) { return _smartSwitchKeyData[a].used < _smartSwitchKeyData[b].used; });
    if (order.size() > 0xFFFF) order.erase(order.begin(), order.end() - 0xFFFF);   // the count is 16 bits (the cap keeps it far below)
    outData.reserve(bytes);
    Uint16 count = (Uint16)order.size();
    outData.push_back((Byte)count);
    outData.push_back((Byte)(count >> 8));
    for (size_t i : order) {
        const SmartSwitchEntry& e = _smartSwitchKeyData[i];
        outData.push_back((Byte)e.key.length());
        outData.insert(outData.end(), e.key.begin(), e.key.end());
        outData.push_back((Byte)e.value);
    }
    _dirty = false;
}

bool isSmartSwitchKeyDirty() {
    return _dirty;
}

int getAppInputMethodStatus(const string& bundleId, const int& currentInputMethod) {
    if (_cacheKey.compare(bundleId) == 0) {
        return _cacheData;
    }
    vector<SmartSwitchEntry>::iterator it = findEntry(bundleId);
    if (it != _smartSwitchKeyData.end()) {
        if (it->used != _clock) {
            it->used = tick();
            _dirty = true;
        }
        _cacheKey = bundleId;
        _cacheData = it->value;
        return _cacheData;
    }
    _cacheKey = bundleId;
    _cacheData = currentInputMethod;
    SmartSwitchEntry e; e.key = bundleId; e.value = _cacheData; e.used = tick();
    _smartSwitchKeyData.insert(lower_bound(_smartSwitchKeyData.begin(), _smartSwitchKeyData.end(), bundleId, keyLess), std::move(e));
    trimToCap(false);
    _dirty = true;
    return -1;
}

void setAppInputMethodStatus(const string& bundleId, const int& language) {
    vector<SmartSwitchEntry>::iterator it = findEntry(bundleId);
    if (it != _smartSwitchKeyData.end()) {
        it->value = language;
        it->used = tick();
    } else {
        SmartSwitchEntry e; e.key = bundleId; e.value = language; e.used = tick();
        _smartSwitchKeyData.insert(lower_bound(_smartSwitchKeyData.begin(), _smartSwitchKeyData.end(), bundleId, keyLess), std::move(e));
        trimToCap(false);
    }
    _dirty = true;
    _cacheKey = bundleId;
    _cacheData = language;
}
