struct Pair { int x; int y; };
struct Block { int lane[6]; };

struct Pair make_pair(int n);
struct Block make_block(int n);
struct Block rotate_block(struct Block input);
struct Pair local_pair(int n);
struct Block local_block(int n);
