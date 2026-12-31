// [dcl.align], [expr.alignof] and [expr.sizeof]. Placement applies to the field.
struct Row {
    int a;
    alignas(16) int b;
    int c;
};
static_assert(alignof(int) == 4);
static_assert(alignof(Row) == 16);
static_assert(sizeof(Row) == 32);
extern "C" {
Row cxx_row = {19, 43, 71};
}
