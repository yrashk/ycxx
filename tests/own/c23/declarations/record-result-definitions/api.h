#define LANES 6
struct Block { int lane[LANES]; };
struct Five { int lane[5]; };
struct Four { int lane[4]; };
struct Triple { int lane[3]; };
struct Pair { int lane[2]; };
struct Single { int lane[1]; };
struct Event { int time; int change; };

struct Block summary(struct Block block, int delta);
struct Five adjust(int, int, int, int, int, int, int, int, int, struct Five, int);
struct Four snapshot(struct Four);
struct Triple shift(int, struct Triple, int);
struct Pair update(struct Pair, int);
struct Single negate(struct Single);
struct Event advance(struct Event);
