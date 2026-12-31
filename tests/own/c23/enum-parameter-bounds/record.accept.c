// N3220 6.6, 6.7.3.3 and 6.7.7.3–4. Preserve the qualified referent.
struct Cell { int index; };
typedef struct Cell Sample;
enum { Width = 3 };
enum Block : int { Batch = 4 };
int read_cells(const struct Cell *);
int read_cells(const Sample [Batch]);
int read_cells(const struct Cell data[(Width + Batch)]);
