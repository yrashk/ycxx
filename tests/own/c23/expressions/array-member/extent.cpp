#include "buffer.h"
extern "C" unsigned long extent(Buffer *);
int main()
{
    return extent(nullptr) != sizeof(Buffer::items);
}
