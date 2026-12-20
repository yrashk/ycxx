// [conv.qual]. Taking the address of a static local preserves const.
void check() {
    static const int cell = 7;
    static int *p = &cell; //! error
}
