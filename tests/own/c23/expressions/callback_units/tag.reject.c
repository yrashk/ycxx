// N3096 6.2.7 and 6.7p4. Same-scope prototypes must agree on the record tag.
typedef int (*Step)(int);
struct Table { int bias; Step step; int tail; };
struct Other { int bias; Step step; int tail; };
int apply(const struct Table *, int);
int apply(const struct Other *, int);
//! error@6:5
