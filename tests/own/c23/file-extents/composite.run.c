// N3096 6.2.7 and 6.9.2. The computed bound survives later omitted bounds.
typedef unsigned short Half;
extern unsigned int cells[];
extern unsigned int cells[sizeof(Half) == 2 ? 3 : -1];
unsigned int cells[] = {17, 25};
extern unsigned int cells[3U];
extern unsigned int cells[];

int main(void) {
    if (sizeof cells != 3 * sizeof(unsigned int)) return 1;
    if (cells[2] != 0) return 2;
    cells[2] = cells[0] + cells[1];
    return cells[2] != 42;
}
