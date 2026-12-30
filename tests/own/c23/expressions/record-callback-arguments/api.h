struct Event { int key; int delta; };
struct Pair { int lane[2]; };
struct Block { int lane[6]; };

typedef int (*Report)(struct Event, struct Event *);
typedef int (*ReadPair)(struct Pair, int, int);
typedef int (*Visit)(struct Block, int, int);

int publish(Report report);
int apply(ReadPair read, struct Pair pair, int seed);
int fold(Visit visit, struct Block block, int seed);
int step(Visit visit, struct Block block, int slot);
