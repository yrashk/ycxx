// N3220 6.7.7.2p1 and 6.7.7.4p14. Only the outer pointer qualifiers drop from the type.
struct Page;
typedef const struct Page *View;
int visit(const struct Page *const volatile page);
int visit(View);
int visit(struct Page const *);
