// N3096 6.5.2.2p2 and 6.5.16.1p1. Conversion cannot discard pointee const.
typedef const struct Page *View;
typedef struct Page *Editor;
int edit(int index, Editor page);
int dispatch(int index, View const page) {
    return edit(index, page); //! error:24
}
