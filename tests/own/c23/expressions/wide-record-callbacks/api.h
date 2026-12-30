struct Pair { int lane[2]; };
struct Block { int lane[6]; };

typedef long long (*Read)(struct Pair, int, long long);
typedef long long (*Visit)(struct Block, int, long long);

long long relay(struct Pair pair, int index, long long value, Read read);
long long fold(struct Block block, int count, long long seed, Visit visit);
