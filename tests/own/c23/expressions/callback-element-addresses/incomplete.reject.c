// N3220 6.5.3.2 and 6.5.7. Subscript arithmetic requires complete elements.
struct Item;
typedef int (*Inspect)(const struct Item *);
int bad(struct Item *p, Inspect inspect) {
    return inspect(&p[1]); //! error:22
}
