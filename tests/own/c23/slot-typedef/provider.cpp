// [dcl.link] and [dcl.fct]. Reorder the caller's slots before returning to C.
extern "C" int read_pair(int **pair);

extern "C" int exchange(int **pair) {
    int *saved = pair[0];
    pair[0] = pair[1];
    pair[1] = saved;
    return read_pair(pair);
}
