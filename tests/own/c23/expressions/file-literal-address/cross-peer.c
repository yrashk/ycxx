#include "cell.h"
extern int *left;
int *right = CELL;

int main(void)
{
    if (!left || !right || left == right) return 1;
    if (*left != 17 || *right != 17) return 2;
    *left = 47;
    *right = 53;
    return *left != 47 || *right != 53;
}
