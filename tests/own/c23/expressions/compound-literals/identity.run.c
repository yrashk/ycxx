// N3096 6.2.4, 6.5.2.5 and 6.7.10. Both objects live through the nested call.
// PEER: observe.cpp
// EXIT: 0
int visit(int *value, int *scratch);

int descend(int n) {
    return visit(&(int){n}, &(int){});
}
