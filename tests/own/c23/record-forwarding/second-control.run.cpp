// [conv.lval] and [expr.call]. Top-level const drops when the argument is read.
typedef const struct Page *View;
int read_page(int index, View page) { return index; }
int dispatch(int index, View const page) { return read_page(index, page); }
int main() { return dispatch(27, nullptr) != 27; }
