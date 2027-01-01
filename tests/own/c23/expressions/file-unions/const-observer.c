#include "api.h"

extern const union Count value;
extern const union Count named;

int main(void)
{
    return value.value != 1031 || named.value != -43;
}
