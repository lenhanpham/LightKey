//
//  Vietnamese.cpp
//  LightKey (based on OpenKey)
//
//  Created by Tuyen on 1/19/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#include "Vietnamese.h"
using namespace std;

// The spelling tables are constexpr data (in the binary, shared, no heap and no start-up code); they used to be
// std::map / std::vector built at start-up (~350 small heap blocks). The rows are the same, in the same order.
#define VN_COUNT(a) (sizeof(a) / sizeof((a)[0]))
template <typename Row> static constexpr bool vnKeysAscending(const VnMapEntry<Row>* e, size_t n) {
    for (size_t i = 1; i < n; i++) if (!(e[i - 1].first < e[i].first)) return false;
    return true;
}

//unicode
Uint16 douKey[][2] = {
    {KEY_A, 0xE2}, //a -> â
    {KEY_E, 0xEA}  //e -> ê
};

static constexpr VnRow16 kVowel_A[] = {
            {KEY_A, KEY_N, KEY_G}, {KEY_A, KEY_G | END_CONSONANT_MASK},
            {KEY_A, KEY_N},
            {KEY_A, KEY_M},
            {KEY_A, KEY_U},
            {KEY_A, KEY_Y},
            {KEY_A, KEY_T},
            {KEY_A, KEY_P},
            {KEY_A},
            {KEY_A, KEY_C},
};
static constexpr VnRow16 kVowel_O[] = {
            {KEY_O, KEY_N, KEY_G}, {KEY_O, KEY_G | END_CONSONANT_MASK},
            {KEY_O, KEY_N},
            {KEY_O, KEY_M},
            {KEY_O, KEY_I},
            {KEY_O, KEY_C},
            {KEY_O, KEY_T},
            {KEY_O, KEY_P},
            {KEY_O}
};
static constexpr VnRow16 kVowel_E[] = {
            {KEY_E, KEY_N, KEY_H}, {KEY_E, KEY_H | END_CONSONANT_MASK},
            {KEY_E, KEY_N, KEY_G}, {KEY_E, KEY_G | END_CONSONANT_MASK},
            {KEY_E, KEY_C, KEY_H}, {KEY_E, KEY_K | END_CONSONANT_MASK},
            {KEY_E, KEY_C},
            {KEY_E, KEY_T},
            {KEY_E, KEY_Y},
            {KEY_E, KEY_U},
            {KEY_E, KEY_P},
            {KEY_E, KEY_C},
            {KEY_E, KEY_N},
            {KEY_E, KEY_M},
            {KEY_E}
};
static constexpr VnRow16 kVowel_W[] = {
            {KEY_O, KEY_N},
            
            {KEY_U, KEY_O, KEY_N, KEY_G}, {KEY_U, KEY_O, KEY_G | END_CONSONANT_MASK},
            
            {KEY_U, KEY_O, KEY_N},
            {KEY_U, KEY_O, KEY_I},
            {KEY_U, KEY_O, KEY_C},
            
            {KEY_O, KEY_I},
            {KEY_O, KEY_P},
            {KEY_O, KEY_M},
            {KEY_O, KEY_A},
            {KEY_O, KEY_T},

            {KEY_U, KEY_N, KEY_G}, {KEY_U, KEY_G | END_CONSONANT_MASK},
            {KEY_A, KEY_N, KEY_G}, {KEY_A, KEY_G | END_CONSONANT_MASK},
            {KEY_U, KEY_N},
            {KEY_U, KEY_M},
            {KEY_U, KEY_C},
            {KEY_U, KEY_A},
            {KEY_U, KEY_I},
            {KEY_U, KEY_T},
            {KEY_U},
            
            {KEY_A, KEY_P},
            {KEY_A, KEY_T},
            {KEY_A, KEY_M},
            
            {KEY_A, KEY_N},
            {KEY_A},
            {KEY_A, KEY_C},
            {KEY_A, KEY_C, KEY_H}, {KEY_A, KEY_K | END_CONSONANT_MASK},
            
            {KEY_O},
            {KEY_U, KEY_U}
};
static constexpr VnMapEntry<VnRow16> kVowel[] = {
    {KEY_A, {kVowel_A, VN_COUNT(kVowel_A)}},
    {KEY_O, {kVowel_O, VN_COUNT(kVowel_O)}},
    {KEY_E, {kVowel_E, VN_COUNT(kVowel_E)}},
    {KEY_W, {kVowel_W, VN_COUNT(kVowel_W)}},
};
extern const VnTableMap<VnRow16> _vowel = {kVowel, VN_COUNT(kVowel)};

static constexpr VnRow32 kVowelCombine_A[] = {
            //fist elem can has end consonant or not
            {0, KEY_A, KEY_I},
            {0, KEY_A, KEY_O},
            {0, KEY_A, KEY_U},
            {0, KEY_A|TONE_MASK, KEY_U},
            {0, KEY_A, KEY_Y},
            {0, KEY_A|TONE_MASK, KEY_Y},
};
static constexpr VnRow32 kVowelCombine_E[] = {
            {0, KEY_E, KEY_O},
            {0, KEY_E|TONE_MASK, KEY_U},
};
static constexpr VnRow32 kVowelCombine_I[] = {
            {1, KEY_I, KEY_E|TONE_MASK, KEY_U},
            {0, KEY_I, KEY_A},
            {1, KEY_I, KEY_E|TONE_MASK},
            {0, KEY_I, KEY_U},
};
static constexpr VnRow32 kVowelCombine_O[] = {
            {0, KEY_O, KEY_A, KEY_I},
            {0, KEY_O, KEY_A, KEY_O},
            {0, KEY_O, KEY_A, KEY_Y},
            {0, KEY_O, KEY_E, KEY_O},
            {1, KEY_O, KEY_A},
            {1, KEY_O, KEY_A|TONEW_MASK},
            {1, KEY_O, KEY_E},
            {0, KEY_O, KEY_I},
            {0, KEY_O|TONE_MASK, KEY_I},
            {0, KEY_O|TONEW_MASK, KEY_I},
            {1, KEY_O, KEY_O},
            {1, KEY_O|TONE_MASK, KEY_O|TONE_MASK},
};
static constexpr VnRow32 kVowelCombine_U[] = {
            {0, KEY_U, KEY_Y, KEY_U},
            {1, KEY_U, KEY_Y, KEY_E|TONE_MASK},
            {0, KEY_U, KEY_Y, KEY_A},
            {0, KEY_U|TONEW_MASK, KEY_O|TONEW_MASK, KEY_U},
            {0, KEY_U|TONEW_MASK, KEY_O|TONEW_MASK, KEY_I},
            {0, KEY_U, KEY_O|TONE_MASK, KEY_I},
            {0, KEY_U, KEY_A|TONE_MASK, KEY_Y},
            {1, KEY_U, KEY_A, KEY_O},
            {1, KEY_U, KEY_A},
            {1, KEY_U, KEY_A|TONEW_MASK},
            {1, KEY_U, KEY_A|TONE_MASK},
            {0, KEY_U|TONEW_MASK, KEY_A},
            {1, KEY_U, KEY_E|TONE_MASK},
            {0, KEY_U, KEY_I},
            {0, KEY_U|TONEW_MASK, KEY_I},
            {1, KEY_U, KEY_O},
            {1, KEY_U, KEY_O|TONE_MASK},
            {0, KEY_U, KEY_O|TONEW_MASK},
            {1, KEY_U|TONEW_MASK, KEY_O|TONEW_MASK},
            {0, KEY_U|TONEW_MASK, KEY_U},
            {1, KEY_U, KEY_Y},
};
static constexpr VnRow32 kVowelCombine_Y[] = {
            {0, KEY_Y, KEY_E|TONE_MASK, KEY_U},
            {1, KEY_Y, KEY_E|TONE_MASK},
};
static constexpr VnMapEntry<VnRow32> kVowelCombine[] = {
    {KEY_A, {kVowelCombine_A, VN_COUNT(kVowelCombine_A)}},
    {KEY_E, {kVowelCombine_E, VN_COUNT(kVowelCombine_E)}},
    {KEY_I, {kVowelCombine_I, VN_COUNT(kVowelCombine_I)}},
    {KEY_O, {kVowelCombine_O, VN_COUNT(kVowelCombine_O)}},
    {KEY_U, {kVowelCombine_U, VN_COUNT(kVowelCombine_U)}},
    {KEY_Y, {kVowelCombine_Y, VN_COUNT(kVowelCombine_Y)}},
};
extern const VnTableMap<VnRow32> _vowelCombine = {kVowelCombine, VN_COUNT(kVowelCombine)};

static constexpr VnRow16 kConsonantD[] = {
    {KEY_D, KEY_E, KEY_N, KEY_H}, {KEY_D, KEY_E, KEY_H | END_CONSONANT_MASK},
    {KEY_D, KEY_E, KEY_N, KEY_G}, {KEY_D, KEY_E, KEY_G | END_CONSONANT_MASK},
    {KEY_D, KEY_E, KEY_C, KEY_H}, {KEY_D, KEY_E, KEY_K | END_CONSONANT_MASK},
    {KEY_D, KEY_E, KEY_N},
    {KEY_D, KEY_E, KEY_C},
    {KEY_D, KEY_E, KEY_M},
    {KEY_D, KEY_E},
    {KEY_D, KEY_E, KEY_T},
    {KEY_D, KEY_E, KEY_U},
    {KEY_D, KEY_E, KEY_O},
    {KEY_D, KEY_E, KEY_P},
    
    {KEY_D, KEY_U, KEY_N, KEY_G}, {KEY_D, KEY_U, KEY_G | END_CONSONANT_MASK},
    {KEY_D, KEY_U, KEY_N},
    {KEY_D, KEY_U, KEY_M},
    {KEY_D, KEY_U, KEY_C},
    {KEY_D, KEY_U, KEY_O},
    {KEY_D, KEY_U, KEY_A},
    {KEY_D, KEY_U, KEY_O, KEY_I},
    {KEY_D, KEY_U, KEY_O, KEY_C},
    {KEY_D, KEY_U, KEY_O, KEY_N},
    {KEY_D, KEY_U, KEY_O, KEY_N, KEY_G}, {KEY_D, KEY_U, KEY_O, KEY_G | END_CONSONANT_MASK},
    {KEY_D, KEY_U},
    {KEY_D, KEY_U, KEY_P},
    {KEY_D, KEY_U, KEY_T},
    {KEY_D, KEY_U, KEY_I},
    
    {KEY_D, KEY_I, KEY_C, KEY_H}, {KEY_D, KEY_I, KEY_K | END_CONSONANT_MASK},
    {KEY_D, KEY_I, KEY_C},
    {KEY_D, KEY_I, KEY_N, KEY_H}, {KEY_D, KEY_I, KEY_H | END_CONSONANT_MASK},
    {KEY_D, KEY_I, KEY_N},
    {KEY_D, KEY_I},
    {KEY_D, KEY_I, KEY_A},
    {KEY_D, KEY_I, KEY_E},
    {KEY_D, KEY_I, KEY_E, KEY_C},
    {KEY_D, KEY_I, KEY_E, KEY_U},
    {KEY_D, KEY_I, KEY_E, KEY_N},
    {KEY_D, KEY_I, KEY_E, KEY_M},
    {KEY_D, KEY_I, KEY_E, KEY_P},
    {KEY_D, KEY_I, KEY_T},
    
    {KEY_D, KEY_O},
    {KEY_D, KEY_O, KEY_A},
    {KEY_D, KEY_O, KEY_A, KEY_N},
    {KEY_D, KEY_O, KEY_A, KEY_N, KEY_G}, {KEY_D, KEY_O, KEY_A, KEY_G | END_CONSONANT_MASK},
    {KEY_D, KEY_O, KEY_A, KEY_N, KEY_H}, {KEY_D, KEY_O, KEY_A, KEY_H | END_CONSONANT_MASK},
    {KEY_D, KEY_O, KEY_A, KEY_M},
    {KEY_D, KEY_O, KEY_E},
    {KEY_D, KEY_O, KEY_I},
    {KEY_D, KEY_O, KEY_P},
    {KEY_D, KEY_O, KEY_C},
    {KEY_D, KEY_O, KEY_N},
    {KEY_D, KEY_O, KEY_N, KEY_G}, {KEY_D, KEY_O, KEY_G | END_CONSONANT_MASK},
    {KEY_D, KEY_O, KEY_M},
    {KEY_D, KEY_O, KEY_T},
    
    {KEY_D, KEY_A},
    {KEY_D, KEY_A, KEY_T},
    {KEY_D, KEY_A, KEY_Y},
    {KEY_D, KEY_A, KEY_U},
    {KEY_D, KEY_A, KEY_I},
    {KEY_D, KEY_A, KEY_O},
    {KEY_D, KEY_A, KEY_P},
    {KEY_D, KEY_A, KEY_C},
    {KEY_D, KEY_A, KEY_C, KEY_H}, {KEY_D, KEY_A, KEY_K | END_CONSONANT_MASK},
    {KEY_D, KEY_A, KEY_N},
    {KEY_D, KEY_A, KEY_N, KEY_H}, {KEY_D, KEY_A, KEY_H | END_CONSONANT_MASK},
    {KEY_D, KEY_A, KEY_N, KEY_G}, {KEY_D, KEY_A, KEY_G | END_CONSONANT_MASK},
    {KEY_D, KEY_A, KEY_M},
    
    {KEY_D}
};
extern const VnTable<VnRow16> _consonantD = {kConsonantD, VN_COUNT(kConsonantD)};

static constexpr VnRow16 kVowelForMark_A[] = {
            {KEY_A, KEY_N, KEY_G}, {KEY_A, KEY_G | END_CONSONANT_MASK},
            {KEY_A, KEY_N},
            {KEY_A, KEY_N, KEY_H}, {KEY_A, KEY_H | END_CONSONANT_MASK},
            {KEY_A, KEY_M},
            {KEY_A, KEY_U},
            {KEY_A, KEY_Y},
            {KEY_A, KEY_T},
            {KEY_A, KEY_P},
            {KEY_A},
            {KEY_A, KEY_C},
            {KEY_A, KEY_I},
            {KEY_A, KEY_O},
            {KEY_A, KEY_C, KEY_H}, {KEY_A, KEY_K | END_CONSONANT_MASK},
};
static constexpr VnRow16 kVowelForMark_O[] = {
            {KEY_O, KEY_O, KEY_N, KEY_G}, {KEY_O, KEY_O, KEY_G | END_CONSONANT_MASK},
            {KEY_O, KEY_N, KEY_G}, {KEY_O, KEY_G | END_CONSONANT_MASK},
            {KEY_O, KEY_O, KEY_N},
            {KEY_O, KEY_O, KEY_C},
            {KEY_O, KEY_O},
            {KEY_O, KEY_N},
            {KEY_O, KEY_M},
            {KEY_O, KEY_I},
            {KEY_O, KEY_C},
            {KEY_O, KEY_T},
            {KEY_O, KEY_P},
            {KEY_O},
            {KEY_O, KEY_Y | END_CONSONANT_MASK},   //teencode only (D53): gòy
};
static constexpr VnRow16 kVowelForMark_E[] = {
            {KEY_E, KEY_N, KEY_H}, {KEY_E, KEY_H | END_CONSONANT_MASK},
            {KEY_E, KEY_N, KEY_G}, {KEY_E, KEY_G | END_CONSONANT_MASK},
            {KEY_E, KEY_C, KEY_H}, {KEY_E, KEY_K | END_CONSONANT_MASK},
            {KEY_E, KEY_C},
            {KEY_E, KEY_T},
            {KEY_E, KEY_Y},
            {KEY_E, KEY_U},
            {KEY_E, KEY_P},
            {KEY_E, KEY_C},
            {KEY_E, KEY_N},
            {KEY_E, KEY_M},
            {KEY_E}
};
static constexpr VnRow16 kVowelForMark_I[] = {
            {KEY_I, KEY_N, KEY_H}, {KEY_I, KEY_H | END_CONSONANT_MASK},
            {KEY_I, KEY_C, KEY_H}, {KEY_I, KEY_K | END_CONSONANT_MASK},
            {KEY_I, KEY_N},
            {KEY_I, KEY_T},
            {KEY_I, KEY_U},
            {KEY_I, KEY_U, KEY_P},
            {KEY_I, KEY_N},
            {KEY_I, KEY_M},
            {KEY_I, KEY_P},
            {KEY_I, KEY_A},
            {KEY_I, KEY_C},
            {KEY_I},
};
static constexpr VnRow16 kVowelForMark_U[] = {
            { KEY_U, KEY_N, KEY_G}, {KEY_U, KEY_G | END_CONSONANT_MASK},
            { KEY_U, KEY_K | END_CONSONANT_MASK},   //teencode only (D53): ừk
            { KEY_U, KEY_I},
            { KEY_U, KEY_O},
            { KEY_U, KEY_Y},
            { KEY_U, KEY_Y, KEY_N},
            { KEY_U, KEY_Y, KEY_T},
            { KEY_U, KEY_Y, KEY_P},
            { KEY_U, KEY_Y, KEY_C, KEY_H}, {KEY_U, KEY_Y, KEY_K | END_CONSONANT_MASK},
            { KEY_U, KEY_Y, KEY_N, KEY_H}, {KEY_U, KEY_Y, KEY_H | END_CONSONANT_MASK},
            { KEY_U, KEY_T},
            { KEY_U, KEY_U},
            { KEY_U, KEY_A},
            { KEY_U, KEY_I},
            { KEY_U, KEY_C},
            { KEY_U, KEY_N},
            { KEY_U, KEY_M},
            { KEY_U, KEY_P},
            { KEY_U}
};
static constexpr VnRow16 kVowelForMark_Y[] = {
            {KEY_Y}
};
static constexpr VnMapEntry<VnRow16> kVowelForMark[] = {
    {KEY_A, {kVowelForMark_A, VN_COUNT(kVowelForMark_A)}},
    {KEY_E, {kVowelForMark_E, VN_COUNT(kVowelForMark_E)}},
    {KEY_Y, {kVowelForMark_Y, VN_COUNT(kVowelForMark_Y)}},
    {KEY_O, {kVowelForMark_O, VN_COUNT(kVowelForMark_O)}},
    {KEY_U, {kVowelForMark_U, VN_COUNT(kVowelForMark_U)}},
    {KEY_I, {kVowelForMark_I, VN_COUNT(kVowelForMark_I)}},
};
static_assert(vnKeysAscending(kVowelForMark, VN_COUNT(kVowelForMark)), "_vowelForMark: listed in key order, the order std::map iterated in");
extern const VnTableMap<VnRow16> _vowelForMark = {kVowelForMark, VN_COUNT(kVowelForMark)};

static constexpr VnRow16 kConsonantTable[] = {
    { KEY_N, KEY_G, KEY_H },
    { KEY_P, KEY_H },
    { KEY_T, KEY_H },
    { KEY_T, KEY_R },
    { KEY_G, KEY_I },
    { KEY_C, KEY_H },
    { KEY_N, KEY_H },
    { KEY_N, KEY_G},
    { KEY_K, KEY_H },
    { KEY_G, KEY_H },
    { KEY_G },
    { KEY_C },
    { KEY_Q },
    { KEY_K },
    { KEY_T },
    { KEY_R },
    { KEY_H },
    { KEY_B },
    { KEY_M },
    { KEY_V },
    { KEY_N },
    { KEY_L },
    { KEY_X },
    { KEY_P },
    { KEY_S },
    { KEY_D },
    { KEY_F | CONSONANT_ALLOW_MASK},
    { KEY_W | CONSONANT_ALLOW_MASK},
    { KEY_Z | CONSONANT_ALLOW_MASK},
    { KEY_J | CONSONANT_ALLOW_MASK},
    { KEY_F | END_CONSONANT_MASK},
    { KEY_W | END_CONSONANT_MASK},
    { KEY_J | END_CONSONANT_MASK},
};
extern const VnTable<VnRow16> _consonantTable = {kConsonantTable, VN_COUNT(kConsonantTable)};

static constexpr VnRow16 kEndConsonantTable[] = {
    { KEY_T }, { KEY_P }, { KEY_C }, { KEY_N }, { KEY_M },
    { KEY_G | END_CONSONANT_MASK }, { KEY_K | END_CONSONANT_MASK }, { KEY_H | END_CONSONANT_MASK },
    { KEY_C, KEY_H }, { KEY_N, KEY_H }, { KEY_N, KEY_G },
};
extern const VnTable<VnRow16> _endConsonantTable = {kEndConsonantTable, VN_COUNT(kEndConsonantTable)};

extern const VnRow<Uint16, 8> _standaloneWbad = {
    KEY_W, KEY_E, KEY_Y, KEY_F, KEY_J, KEY_K, KEY_Z
};

static constexpr VnRow16 kDoubleWAllowed[] = {
    {KEY_T, KEY_R},
    {KEY_T, KEY_H},
    {KEY_C, KEY_H},
    {KEY_N, KEY_H},
    {KEY_N, KEY_G},
    {KEY_K, KEY_H},
    {KEY_G, KEY_I},
    {KEY_P, KEY_H},
    {KEY_G, KEY_H},
};
extern const VnTable<VnRow16> _doubleWAllowed = {kDoubleWAllowed, VN_COUNT(kDoubleWAllowed)};


/* Unicode (precomposed) characters for each key with its tone/mark (zero-heap flat lookup). */
Uint16 unicodeTableLookup(Uint32 key, int index) {
    static const Uint16 kA[14]  = {0x00C2, 0x00E2, 0x0102, 0x0103, 0x00C1, 0x00E1, 0x00C0, 0x00E0, 0x1EA2, 0x1EA3, 0x00C3, 0x00E3, 0x1EA0, 0x1EA1};
    static const Uint16 kO[14]  = {0x00D4, 0x00F4, 0x01A0, 0x01A1, 0x00D3, 0x00F3, 0x00D2, 0x00F2, 0x1ECE, 0x1ECF, 0x00D5, 0x00F5, 0x1ECC, 0x1ECD};
    static const Uint16 kU[14]  = {0x0000, 0x0000, 0x01AF, 0x01B0, 0x00DA, 0x00FA, 0x00D9, 0x00F9, 0x1EE6, 0x1EE7, 0x0168, 0x0169, 0x1EE4, 0x1EE5};
    static const Uint16 kE[14]  = {0x00CA, 0x00EA, 0x0000, 0x0000, 0x00C9, 0x00E9, 0x00C8, 0x00E8, 0x1EBA, 0x1EBB, 0x1EBC, 0x1EBD, 0x1EB8, 0x1EB9};
    static const Uint16 kD[2]   = {0x0110, 0x0111};
    static const Uint16 kAT[10] = {0x1EA4, 0x1EA5, 0x1EA6, 0x1EA7, 0x1EA8, 0x1EA9, 0x1EAA, 0x1EAB, 0x1EAC, 0x1EAD};
    static const Uint16 kAW[10] = {0x1EAE, 0x1EAF, 0x1EB0, 0x1EB1, 0x1EB2, 0x1EB3, 0x1EB4, 0x1EB5, 0x1EB6, 0x1EB7};
    static const Uint16 kOT[10] = {0x1ED0, 0x1ED1, 0x1ED2, 0x1ED3, 0x1ED4, 0x1ED5, 0x1ED6, 0x1ED7, 0x1ED8, 0x1ED9};
    static const Uint16 kOW[10] = {0x1EDA, 0x1EDB, 0x1EDC, 0x1EDD, 0x1EDE, 0x1EDF, 0x1EE0, 0x1EE1, 0x1EE2, 0x1EE3};
    static const Uint16 kUW[10] = {0x1EE8, 0x1EE9, 0x1EEA, 0x1EEB, 0x1EEC, 0x1EED, 0x1EEE, 0x1EEF, 0x1EF0, 0x1EF1};
    static const Uint16 kET[10] = {0x1EBE, 0x1EBF, 0x1EC0, 0x1EC1, 0x1EC2, 0x1EC3, 0x1EC4, 0x1EC5, 0x1EC6, 0x1EC7};
    static const Uint16 kI[10]  = {0x00CD, 0x00ED, 0x00CC, 0x00EC, 0x1EC8, 0x1EC9, 0x128,  0x129,  0x1ECA, 0x1ECB};
    static const Uint16 kY[10]  = {0x00DD, 0x00FD, 0x1EF2, 0x1EF3, 0x1EF6, 0x1EF7, 0x1EF8, 0x1EF9, 0x1EF4, 0x1EF5};
    if (index < 0) return 0;
    switch (key) {
        case KEY_A:            return index < 14 ? kA[index]  : 0;
        case KEY_O:            return index < 14 ? kO[index]  : 0;
        case KEY_U:            return index < 14 ? kU[index]  : 0;
        case KEY_E:            return index < 14 ? kE[index]  : 0;
        case KEY_D:            return index < 2  ? kD[index]  : 0;
        case KEY_A|TONE_MASK:  return index < 10 ? kAT[index] : 0;
        case KEY_A|TONEW_MASK: return index < 10 ? kAW[index] : 0;
        case KEY_O|TONE_MASK:  return index < 10 ? kOT[index] : 0;
        case KEY_O|TONEW_MASK: return index < 10 ? kOW[index] : 0;
        case KEY_U|TONEW_MASK: return index < 10 ? kUW[index] : 0;
        case KEY_E|TONE_MASK:  return index < 10 ? kET[index] : 0;
        case KEY_I:            return index < 10 ? kI[index]  : 0;
        case KEY_Y:            return index < 10 ? kY[index]  : 0;
        default:               return 0;
    }
}

Uint16 keyCodeToCharacter(const Uint32& keyCode) {
    bool caps = (keyCode & CAPS_MASK) != 0;
    switch (keyCode & ~CAPS_MASK) {
        case KEY_A: return caps ? 'A' : 'a';
        case KEY_B: return caps ? 'B' : 'b';
        case KEY_C: return caps ? 'C' : 'c';
        case KEY_D: return caps ? 'D' : 'd';
        case KEY_E: return caps ? 'E' : 'e';
        case KEY_F: return caps ? 'F' : 'f';
        case KEY_G: return caps ? 'G' : 'g';
        case KEY_H: return caps ? 'H' : 'h';
        case KEY_I: return caps ? 'I' : 'i';
        case KEY_J: return caps ? 'J' : 'j';
        case KEY_K: return caps ? 'K' : 'k';
        case KEY_L: return caps ? 'L' : 'l';
        case KEY_M: return caps ? 'M' : 'm';
        case KEY_N: return caps ? 'N' : 'n';
        case KEY_O: return caps ? 'O' : 'o';
        case KEY_P: return caps ? 'P' : 'p';
        case KEY_Q: return caps ? 'Q' : 'q';
        case KEY_R: return caps ? 'R' : 'r';
        case KEY_S: return caps ? 'S' : 's';
        case KEY_T: return caps ? 'T' : 't';
        case KEY_U: return caps ? 'U' : 'u';
        case KEY_V: return caps ? 'V' : 'v';
        case KEY_W: return caps ? 'W' : 'w';
        case KEY_X: return caps ? 'X' : 'x';
        case KEY_Y: return caps ? 'Y' : 'y';
        case KEY_Z: return caps ? 'Z' : 'z';
        case KEY_1: return caps ? '!' : '1';
        case KEY_2: return caps ? '@' : '2';
        case KEY_3: return caps ? '#' : '3';
        case KEY_4: return caps ? '$' : '4';
        case KEY_5: return caps ? '%' : '5';
        case KEY_6: return caps ? '^' : '6';
        case KEY_7: return caps ? '&' : '7';
        case KEY_8: return caps ? '*' : '8';
        case KEY_9: return caps ? '(' : '9';
        case KEY_0: return caps ? ')' : '0';
        case KEY_BACKQUOTE:     return caps ? '~' : '`';
        case KEY_MINUS:         return caps ? '_' : '-';
        case KEY_EQUALS:        return caps ? '+' : '=';
        case KEY_LEFT_BRACKET:  return caps ? '{' : '[';
        case KEY_RIGHT_BRACKET: return caps ? '}' : ']';
        case KEY_BACK_SLASH:    return caps ? '|' : '\\';
        case KEY_SEMICOLON:     return caps ? ':' : ';';
        case KEY_QUOTE:         return caps ? '"' : '\'';
        case KEY_COMMA:         return caps ? '<' : ',';
        case KEY_DOT:           return caps ? '>' : '.';
        case KEY_SLASH:         return caps ? '?' : '/';
        case KEY_SPACE:         return caps ? 0 : ' ';
        default: return 0;
    }
}
