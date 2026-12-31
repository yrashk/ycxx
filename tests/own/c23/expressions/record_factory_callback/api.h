struct Pair { int x; int y; };
struct Block { int lane[6]; };

typedef struct Pair (*PairFactory)(int);
typedef struct Block (*BlockFactory)(int);

struct Pair forward_pair(PairFactory make, int n);
struct Block forward_block(struct Block (*make)(int), int n);
int inspect_pair(struct Pair (*make)(int), int n);
int inspect_block(BlockFactory make, int n);
