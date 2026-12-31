extern "C" {
#include "api.h"
}

int main()
{
    Node a = {nullptr, 3};
    a.next = &a;
    if (self_link(&a, 13) != 13 || a.key != 13 || a.next != &a) return 1;
    Left b = {nullptr, 5};
    Right c = {&b, 7};
    b.peer = &c;
    if (mutual_link(&b, -17) != -17 || b.number != -17) return 2;
    if (b.peer != &c || c.owner != &b || c.weight != 7) return 3;
    return a.next != &a || a.key != 13;
}
