// N3096 6.8.6.4. The local scalar hides the compatible file object.
struct Entry { int key; };
struct Entry item = { 31 };
struct Entry bad(int item) { return item; }
//! error@4:37
