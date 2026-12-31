#include "api.h"

struct Packet partial = {.buf = {11, 13}, 17};
struct Packet onward = {.buf[1] = 19, 23, 29};
struct Packet flat = {31, 37, 41, 43, 47};
struct Packet replaced = {.buf = {53, 59, 61}, .buf = {67}, 71};
struct Packet patched = {.buf = {73, 79, 83}, .buf[1] = 89, .end = 97};
struct Group packed = {{127, [2] = 211, 251}, 103};
