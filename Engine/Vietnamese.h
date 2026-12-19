//
//  Vietnamese.h
//  LightKey (based on OpenKey)
//
//  Created by Tuyen on 1/19/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#ifndef Vietnamese_h
#define Vietnamese_h
#include "DataType.h"
#include <vector>
#include <map>
#include <cstddef>
#include <initializer_list>

using namespace std;

extern Uint16 douKey[2][2];

/// The spelling tables are constant data (no heap, no start-up code), read like the std::vector / std::map they were.
/// One row of key codes: fixed capacity N, size() and operator[].
template <typename T, int N> struct VnRow {
    T v[N]; unsigned char n;
    constexpr VnRow() : v{}, n(0) {}
    constexpr VnRow(std::initializer_list<T> l) : v{}, n(0) { for (T x : l) v[n++] = x; }   // more than N: a compile error
    constexpr size_t size() const { return n; }
    constexpr const T& operator[](size_t i) const { return v[i]; }
};
typedef VnRow<Uint16, 5> VnRow16;
typedef VnRow<Uint32, 4> VnRow32;
/// A list of rows.
template <typename Row> struct VnTable {
    const Row* rows; size_t n;
    constexpr size_t size() const { return n; }
    constexpr const Row& operator[](size_t i) const { return rows[i]; }
};
/// Rows for each key (the std::map's pairs: first = key, second = rows), listed in key order where it is iterated.
template <typename Row> struct VnMapEntry { Uint16 first; VnTable<Row> second; };
template <typename Row> struct VnTableMap {
    const VnMapEntry<Row>* e; size_t n;
    /// The rows for `key`; none for a key that has no rows (std::map's operator[] added an empty list then).
    const VnTable<Row>& operator[](Uint16 key) const {
        for (size_t i = 0; i < n; i++) if (e[i].first == key) return e[i].second;
        static const VnTable<Row> none = {nullptr, 0};
        return none;
    }
    const VnMapEntry<Row>* begin() const { return e; }
    const VnMapEntry<Row>* end() const { return e + n; }
};

extern const VnTableMap<VnRow16> _vowel;
extern const VnTableMap<VnRow32> _vowelCombine;
extern const VnTableMap<VnRow16> _vowelForMark;
extern const VnTable<VnRow16> _consonantD;
extern const VnTable<VnRow16> _consonantTable;
extern const VnTable<VnRow16> _endConsonantTable;
extern const VnRow<Uint16, 8> _standaloneWbad;
extern const VnTable<VnRow16> _doubleWAllowed;

extern Uint16 unicodeTableLookup(Uint32 key, int index);
extern Uint16 keyCodeToCharacter(const Uint32& keyCode);
#endif /* Vietnamese_h */
