// N3096 6.7.6.3p14 and 6.9.1p9-11. The second formal is a const pointer to const data.
typedef const struct Page *View;
int read_page(int index, View page) { return index; }
int dispatch(int index, View const page) { return read_page(index, page); }
int main(void) { return dispatch(27, nullptr) != 27; }
