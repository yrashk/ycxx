struct Pair { int lane[2]; };
struct Block { int lane[6]; };

int relay(struct Pair *source, struct Pair small, int bias, struct Block *origin,
          struct Block large, int tail);
int verify(int, int, int, int, int, int, int, int, struct Pair, int, struct Block, int);

struct Single { int lane[1]; };
struct Triple { int lane[3]; };

int check_stack(int, int, int, int, int, int, int, int, int,
                struct Single, int, struct Triple, int);
