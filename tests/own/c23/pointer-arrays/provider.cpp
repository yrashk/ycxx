// [dcl.link]. Receive the first pointer slot from the C caller.
extern "C" int change(int **items) {
    if (*items[0] != 13 || *items[1] != 17 || items[2] != nullptr) return 1;
    *items[1] = 29;
    items[2] = items[0];
    return 0;
}
