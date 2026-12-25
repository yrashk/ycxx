// N3096 6.7.8p3 and N3220 6.7.9p3. The second alias already denotes the same structure.
typedef struct Point { int x; int y; } Position;
typedef Position Location;
typedef struct Point { int x; int y; } Location;
