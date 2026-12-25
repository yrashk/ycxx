// N3220 6.7.7.2p2 and 6.7.7.4p14. Parameter adjustment preserves pointee const.
struct Page;
typedef const struct Page *View;
int visit(View);
int visit(struct Page *const page); //! error:5
