#include "api.h"

extern "C" {
extern int *left;
extern int *right;
extern Point *east;
extern Point *west;
}

static void change()
{
    *left = 37;
    *right = 41;
    east->x = 47;
    west->y = 53;
}

int main()
{
    if (!left || !right || left == right || *left != 13 || *right != 13) return 1;
    if (!east || !west || east == west) return 2;
    if (east->x || west->x || east->y != 23 || west->y != 23) return 3;
    change();
    if (*left != 37 || *right != 41) return 4;
    return east->x != 47 || east->y != 23 || west->x || west->y != 53;
}
