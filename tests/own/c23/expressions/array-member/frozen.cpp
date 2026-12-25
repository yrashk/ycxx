#include "buffer.h"
extern "C" const int *frozen(Buffer *);
int main()
{
    Buffer b{17, {2, 3, 5}, {7, 11, 13}, 19};
    const int *a = frozen(&b);
    return a != &b.frozen[0] || a[2] != 13;
}
