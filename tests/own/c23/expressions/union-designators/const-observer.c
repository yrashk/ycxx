#include "const-member.h"

int inspect(union Sample *p)
{
    return p->full;
}

int main(void)
{
    return select_full(1027) != 1027 || select_full(-19) != -19;
}
