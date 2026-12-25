#include "state.h"
extern "C" State *pick(State *, State *, int);

int main()
{
    State a{11}, b{22};
    if (pick(&a, &b, -3) != &a || pick(&a, &b, 7) != &b) return 1;
    if (pick(&a, &b, 0) != nullptr || pick(nullptr, &b, -3) != nullptr) return 2;
    if (pick(&b, &a, 7) != &a || pick(&a, nullptr, 7) != nullptr) return 3;
    return a.value != 11 || b.value != 22;
}
