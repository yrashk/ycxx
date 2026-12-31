struct Cell { int value; };
typedef struct Cell Cell;

struct Cell *recover(void *ctx);
Cell *replace(void *ctx, int value);
const Cell *view(const void *ctx);
