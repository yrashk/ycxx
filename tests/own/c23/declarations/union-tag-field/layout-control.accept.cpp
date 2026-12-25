// [class.union], [dcl.type.cv] and [expr.sizeof]. Both records have interior and trailing padding.
#include "expr.h"
#include "qualified.accept.c"
static_assert(__builtin_offsetof(Value, number) == 0 && __builtin_offsetof(Value, pair) == 0);
static_assert(sizeof(Value) == 16 && alignof(Value) == 8);
static_assert(__builtin_offsetof(Expr, value) == 8 && __builtin_offsetof(Expr, flags) == 24);
static_assert(sizeof(Expr) == 32 && alignof(Expr) == 8);
static_assert(__is_same(decltype(Packet::original), const Payload));
static_assert(__is_same(decltype(Packet::current), volatile Payload));
static_assert(__builtin_offsetof(Payload, bytes) == 0 && __builtin_offsetof(Payload, word) == 0);
static_assert(sizeof(Payload) == 16 && alignof(Payload) == 8);
static_assert(__builtin_offsetof(Packet, original) == 8);
static_assert(__builtin_offsetof(Packet, current) == 24 && __builtin_offsetof(Packet, end) == 40);
static_assert(sizeof(Packet) == 48 && alignof(Packet) == 8);
