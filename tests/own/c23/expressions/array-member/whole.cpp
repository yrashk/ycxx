#include "buffer.h"
extern "C" int whole(Buffer *);
int main()
{
    Buffer b{};
    return whole(&b) != 1;
}
