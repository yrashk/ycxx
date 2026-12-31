struct Pair { int first; int second; };
struct Block { int lane[6]; };

struct Pair make_pair(int n);
struct Block make_block(int n);
int read_pair(int n);
int read_block(int n);
struct Block wide(int n, int delta);
int read_wide(int n);
