struct Tick { int value; };
struct Event { int time; int change; };
typedef struct Event Entry;
struct Triple { int x; int y; int z; };
typedef struct Quad { int a; int b; int c; int d; } Block;

int read_tick(struct Tick);
int push(struct Event *original, Entry item);
int weigh(struct Triple);
int snapshot(int bias, struct Quad);
int inspect(struct Event *original, struct Event *local);
