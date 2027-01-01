#include "packet.h"
void *malloc(unsigned long);
void free(void *);

int main(void)
{
    struct Packet *p = malloc(sizeof(*p) + 3 * sizeof(double));
    if (!p) return 1;
    p->tag = 17;
    p->d[0] = 11.;
    p->d[1] = 13.;
    p->d[2] = 19.;
    int next = put(p, 1);
    int failed = next != 2 || p->tag != 17 || p->d[0] != 11. || p->d[1] != 42. || p->d[2] != 19.;
    free(p);
    return failed;
}
