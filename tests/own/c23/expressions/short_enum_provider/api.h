typedef enum { Bad = -1, Good = 0 } Status;
typedef enum { Slow = 3, Fast = 9 } Mode;

Status run(int x);
Status choose(int x, Mode mode);
int both(int seed, int x);
int either(int seed, int x);
int mixed(int seed, int x);
