// [conv.qual] and [expr.call]. A pointer to const cannot implicitly lose pointee const.
typedef const struct Page *View;
typedef struct Page *Editor;
int edit(int index, Editor page);
int dispatch(int index, View const page) {
    return edit(index, page); //! error
}
