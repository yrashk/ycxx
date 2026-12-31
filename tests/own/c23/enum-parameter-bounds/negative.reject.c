// N3220 6.7.7.3. A fixed enumerator can yield a negative bound.
struct Item { int key; };
enum Limit : int { Count = 2 };
int read_items(struct Item items[(Count - 3)]); //! error
