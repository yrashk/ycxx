// N3096 6.2.1 and 6.8.1. Nested blocks share the function's label name space.
int bad(int x) {
retry:
    ++x;
    {
    retry: //! error:5
        return x;
    }
}
