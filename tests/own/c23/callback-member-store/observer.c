#include "records.h"

int replacement_alloc(const unsigned char *bytes, int count, int scale)
{
    return bytes[0] + scale * 19 - count;
}

int main(void)
{
    const unsigned char bytes[] = {233};
    CallbackSlot missing = {17, nullptr, replacement_alloc};
    CallbackSlot occupied = {19, replacement_alloc, nullptr};
    if (install_callback(nullptr) != 7)
        return 1;
    if (install_callback(&missing) != 11 || missing.alloc != default_alloc ||
        missing.alloc(bytes, -7, 29) != 45 || missing.spare != replacement_alloc || missing.marker != 17)
        return 2;
    if (install_callback(&occupied) != 11 || occupied.alloc != replacement_alloc ||
        occupied.alloc(bytes, -7, 29) != 791 || occupied.spare != nullptr || occupied.marker != 19)
        return 3;
    return 0;
}
