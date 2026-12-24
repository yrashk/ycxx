#include "types.h"

int main()
{
    Cargo one{103}, two{211};
    const Cargo three{307}, four{401};
    if (select_next(&one, &two) != &two || select_next(&two, &one) != &one)
        return 1;
    if (select_next(&one, nullptr) != nullptr || select_next(nullptr, &two) != &two)
        return 2;
    if (select_const(&three, &four) != &four || select_const(&four, &three) != &three)
        return 3;
    if (select_const(&three, nullptr) != nullptr || select_const(nullptr, &four) != &four)
        return 4;
    if (select_next(&one, &two)->payload != 211 || select_const(&three, &four)->payload != 401)
        return 5;
    return 0;
}
