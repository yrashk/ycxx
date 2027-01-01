#include "api.h"

struct Box mixed = {.p.b = 3, .buf[1] = 4, 5};
struct Box braced = {{7}, {11, 13}};
struct Box flat = {17, 19, 23, 29, 31};
struct Box patched = {.p = {37, 41}, .p.b = 43};
struct Box replaced = {.p.b = 47, .p = {53}, 59};
struct Box onward = {.p.b = 61, 67, 71};
