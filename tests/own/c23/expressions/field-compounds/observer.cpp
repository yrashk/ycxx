extern "C" {
#include "api.h"
}

static bool matches(const Values &v, unsigned int word, unsigned long wide, unsigned short small) {
    return v.before == 41 && v.after == 53 && v.word == word && v.wide == wide && v.small == small;
}

int main() {
    Values v{};
    v = {41, 0x3U, 0x100000003UL, 3, 53};
    adjust(&v, -5);
    if (!matches(v, 0xfffffffeU, 0xfffffffeUL, 65534)) return 1;
    v = {41, 0x3U, 0x100000003UL, 3, 53};
    reduce(&v, 13);
    if (!matches(v, 0xfffffff6U, 0xfffffff6UL, 65526)) return 2;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    multiply(&v, 3);
    if (!matches(v, 0x8000009fU, 0x30000009fUL, 65521)) return 3;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    divide(&v, 7);
    if (!matches(v, 0x12492499U, 0x2492492cUL, 9361)) return 4;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    take_remainder(&v, 17);
    if (!matches(v, 0xbU, 0x3UL, 13)) return 5;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    left(&v, 3);
    if (!matches(v, 0x1a8U, 0x8000001a8UL, 65496)) return 6;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    right(&v, 4);
    if (!matches(v, 0x8000003U, 0x10000003UL, 4095)) return 7;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    mask(&v, 93);
    if (!matches(v, 0x15U, 0x15UL, 89)) return 8;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    combine(&v, 38);
    if (!matches(v, 0x80000037U, 0x100000037UL, 65535)) return 9;
    v = {41, 0x80000035U, 0x100000035UL, 65531, 53};
    toggle(&v, 87);
    if (!matches(v, 0x80000062U, 0x100000062UL, 65452)) return 10;
    return 0;
}
