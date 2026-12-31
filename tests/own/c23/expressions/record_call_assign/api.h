struct Pair { int left; int right; };
struct Block { int lane[6]; };

struct Pair split(int n);
struct Block make_block(int n);
struct Block reverse_block(struct Block prior);
int replace_pair(int n);
int replace_block(int n);
