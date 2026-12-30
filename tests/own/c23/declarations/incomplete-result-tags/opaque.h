struct Block;
struct Block summary(struct Block block, int delta);
typedef struct Block Packet;
Packet summary(Packet, int);

struct Event;
typedef struct Event Entry;
Entry next_event(int);
struct Event next_event(int index);
