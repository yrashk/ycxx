struct Item { int x; int y; };
struct Pair { struct Item elements[2]; };
struct Triple { struct Item elements[3]; };

struct Pair copy_pair(struct Pair value);
struct Triple copy_triple(struct Triple value);
int relay(struct Pair small, struct Triple wide);
int observe(struct Pair small, struct Triple wide);
