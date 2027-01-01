#include "api.h"

int direct(void);
int nested(void);

int inspect(struct Row *p)
{
    if (p->head || p->end || p->a[0])
        return -1;
    if (p->a[1] == 7 && p->a[2] == 0)
        return 1;
    if (p->a[1] == 0 && p->a[2] == 7)
        return 2;
    return -1;
}

int main(void)
{
    return direct() != 1 || nested() != 2;
}
