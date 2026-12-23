// [dcl.ptr], [class.mem.general]. Check each qualifier and the native LP64 layout.
#include "node.h"
#include "index.h"
static_assert(__is_same(decltype(Node::previous), Node *const *volatile));
static_assert(__is_same(decltype(Index::entry), Segment *));
static_assert(__is_same(decltype(Index::head), const Segment *volatile *const));
static_assert(__is_same(decltype(Index::tail), volatile Segment *const *volatile *const));
#if __SIZEOF_POINTER__ == 8
static_assert(sizeof(Node) == 16 && alignof(Node) == 8);
static_assert(__builtin_offsetof(Node, marker) == 8);
static_assert(sizeof(Index) == 40 && alignof(Index) == 8);
static_assert(__builtin_offsetof(Index, tail) == 24);
#endif
