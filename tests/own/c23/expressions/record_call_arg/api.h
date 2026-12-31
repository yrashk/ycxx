struct Pair { int first; int last; };
struct Block { int lane[6]; };

typedef int (*ReadPair)(struct Pair, int);
typedef int (*ReadBlock)(struct Block, int);

struct Pair make_pair(int n);
struct Block make_block(int n);
int consume_pair(struct Pair input, int offset);
int consume_block(struct Block input, int offset);
int direct_pair(int n);
int direct_block(int n);
int apply_pair(ReadPair read, int n);
int apply_block(ReadBlock read, int n);
