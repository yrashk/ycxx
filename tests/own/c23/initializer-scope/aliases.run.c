// N3096 6.5.3.4, 6.5.4 and 6.6. Use an earlier type name in both contexts.
typedef unsigned short Unit;
typedef unsigned char Byte;
static int unit_size = sizeof(Unit);
static int low = (Byte)297;
static unsigned int mask = sizeof(Unit) == 2 ? (Unit)-1 : 1 / 0;

int main(void) {
    if (unit_size != 2 || low != 41) return 1;
    return mask != 65535U;
}
