// [class.mem.general] and [dcl.ptr]. Verify declaration order and independent qualifiers.
#include "links.h"
#include "aliases.accept.c"
static_assert(__is_same(decltype(Node::next), Node *));
static_assert(__is_same(decltype(Index::slot), const Item **));
static_assert(__is_same(decltype(Index::head), const Item *const));
static_assert(__is_same(decltype(Index::tail), const Item *volatile *const));
static_assert(__is_same(decltype(Index::last), const Item *));
static_assert(__is_same(decltype(Task::owner), const Task *const *volatile));
static_assert(__is_same(decltype(Task::first), const Task *));
static_assert(__is_same(decltype(Task::last), const Task **));
static_assert(__builtin_offsetof(Node, prev) == 8 && __builtin_offsetof(Node, next) == 16);
static_assert(__builtin_offsetof(Index, slot) == 8 && __builtin_offsetof(Index, head) == 16);
static_assert(__builtin_offsetof(Index, tail) == 24 && __builtin_offsetof(Index, last) == 32);
static_assert(__builtin_offsetof(Index, end) == 40 && sizeof(Index) == 48);
