struct Pair { int x; int y; };
struct Block { int lane[6]; };

struct Pair make_pair(int n);
struct Block shift_block(struct Block input, int step);
struct Pair forward_pair(int n);
struct Block forward_block(struct Block input, int n);
