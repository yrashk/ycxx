// GNU compatibility probe (#4709). Link with aliases-observer.cpp.
// Compile this C source with -DEXPECT_SIGNATURE=1 for Clang and YCXX -fcompat=clang.
typedef struct Node *Handle;
typedef struct Node Node;
typedef int Index;

void observe_aliases(int, int, unsigned long, const char *);

static int test(Handle a, Node *b, struct Node *c, const Index i) {
#ifdef EXPECT_SIGNATURE
    observe_aliases(i, 1, sizeof(__extension__ __PRETTY_FUNCTION__), __extension__ __PRETTY_FUNCTION__);
#else
    observe_aliases(i, 0, sizeof(__extension__ __PRETTY_FUNCTION__), __extension__ __PRETTY_FUNCTION__);
#endif
    return i;
}

int exercise_aliases(struct Node *node, int i) {
    return test(node, node, node, i);
}
