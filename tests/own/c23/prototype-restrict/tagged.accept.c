// N3220 6.7.7.2p1 and 6.7.7.4p14. The pointed-to type retains its const qualifier.
struct Page;
int print_page(const struct Page *const restrict volatile page);
int print_page(const struct Page *);
