// [expr.sizeof] and [class.copy.assign]. Copy a fixed prefix with space for extra bytes.
// EXIT: 0
extern "C" void *malloc(unsigned long);
extern "C" void free(void *);
struct Packet { int count; };

int main()
{
    Packet *p = static_cast<Packet *>(malloc(sizeof(*p) + sizeof(double)));
    if (!p) return 1;
    Packet *q = static_cast<Packet *>(malloc(sizeof(*q) + 2 * sizeof(double)));
    if (!q) {
        free(p);
        return 2;
    }
    p->count = 17;
    *q = *p;
    int result = q->count;
    free(q);
    free(p);
    return result != 17;
}
