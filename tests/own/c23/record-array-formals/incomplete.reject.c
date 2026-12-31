// N3220 6.7.7.3. Even an omitted outer bound requires a complete element here.
struct Item;
int read_items(struct Item items[]); //! error
struct Item { int key; };
