// N3096 6.5.2.2, 6.5.16.1 and 6.7.2.1p23. Only the fixed prefix is assigned.
// EXIT: 0
void *malloc(unsigned long);
void free(void *);
struct Packet { int count; double data[]; };
struct Packet *s1;
struct Packet *s2;

int main(void)
{
    s1 = malloc(sizeof(struct Packet) + 64);
    if (!s1) return 1;
    s2 = malloc(sizeof(struct Packet) + 32);
    if (!s2) {
        free(s1);
        return 2;
    }
    s2->count = 23;
    *s1 = *s2;
    int result = s1->count;
    free(s2);
    free(s1);
    return result != 23;
}
