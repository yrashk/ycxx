// N3220 6.7.7.3. Validate the bound before discarding it from the signature.
struct Item { int key; };
int read_items(struct Item items[0]);
//! error[gcc]@3:28
//! error[clang]@3:34
//! error[ycxx]@3:34
