#include "state.h"

int main()
{
    State a{11}, b{22};
    if (second(&a, &b) != &b || second(&b, &a) != &a) return 1;
    if (second(&a, nullptr) != nullptr || second(nullptr, &a) != &a) return 2;
    if (empty_slot(&a) != nullptr || empty_slot(nullptr) != nullptr) return 3;
    if (retain(&b) != &b || retain(nullptr) != nullptr) return 4;
    return a.value != 11 || b.value != 22;
}
