// N3096 6.5.2.2. The linked object has an incompatible tag.
struct Entry { int key; };
struct Other { int key; };
extern struct Other item;
int read_key(struct Entry);
int bad(void) { return read_key(item); }
//! error@6:33
