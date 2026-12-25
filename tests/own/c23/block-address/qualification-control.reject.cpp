// [conv.qual]. A pointer to int cannot bind to a const int object.
// FLAGS: -pedantic-errors
static const int limit = 11;
void check() {
    static int *p = &limit; //! error
}
