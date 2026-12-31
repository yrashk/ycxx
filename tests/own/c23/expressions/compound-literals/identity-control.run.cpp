// [basic.stc.auto] and [expr.call]. Use two named automatic objects per invocation.
// PEER: observe.cpp
// EXIT: 0
extern "C" int visit(int *value, int *scratch);

extern "C" int descend(int n) {
    int value = n;
    int scratch = 0;
    return visit(&value, &scratch);
}
