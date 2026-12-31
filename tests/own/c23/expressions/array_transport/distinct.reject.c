// N3096 6.2.7 and 6.7.6.3. Identical arrays do not unify the enclosing tags.
struct Item { int x; int y; };
struct East { struct Item elements[2]; };
struct West { struct Item elements[2]; };
int submit(struct East);
int submit(struct West value) { return 0; } //! error:5
