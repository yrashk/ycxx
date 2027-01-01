// N3096 6.2.1, 6.5.3.4 and 6.7.2.1p23. Neither sizeof reads the new pointer.
// EXIT: 0
void *malloc(unsigned long);
void free(void *);
struct Packet { int count; double data[]; };

int main(void)
{
    struct Packet *p = malloc(sizeof(*p) + sizeof(double));
    if (!p) return 1;
    struct Packet *q = malloc(sizeof(*q) + 2 * sizeof(double));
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
