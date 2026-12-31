extern "C" {
#include "fields.h"
}

int main()
{
    Bits low = {0};
    Bits high = {255};
    int result = classify(&low);
    if (result) return result;
    return classify(&high);
}
