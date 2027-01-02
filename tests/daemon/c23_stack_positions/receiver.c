// Original typed callees. Build as C23 or C++26, apart from the assembly caller.
#include "probe.h"
int receive8(int pick, int b, int c, int d, int e, int f, int g, int h,
             struct First first, int between, struct Last last, int end)
{
    if (pick == 1) return first.a[0];
    if (pick == 2) return between;
    if (pick == 3) return last.a[0];
    if (pick == 4) return last.a[1];
    if (pick == 5) return last.a[2];
    return end;
}
int receive9(int pick, int b, int c, int d, int e, int f, int g, int h, int ninth,
             struct First first, int between, struct Last last, int end)
{
    if (pick == 7) return ninth;
    if (pick == 1) return first.a[0];
    if (pick == 2) return between;
    if (pick == 3) return last.a[0];
    if (pick == 4) return last.a[1];
    if (pick == 5) return last.a[2];
    return end;
}

int receive_last9(int pick, int b, int c, int d, int e, int f, int g, int h, int ninth,
                  struct Last last, int end)
{
    if (pick == 1) return last.a[0];
    if (pick == 2) return last.a[1];
    if (pick == 3) return last.a[2];
    if (pick == 5) return ninth;
    return end;
}

int receive_last7(int pick, int b, int c, int d, int e, int f, int g,
                  struct Last last, int end)
{
    if (pick == 1) return last.a[0];
    if (pick == 2) return last.a[1];
    if (pick == 3) return last.a[2];
    return end;
}

int receive_pair8(int pick, int b, int c, int d, int e, int f, int g, int h,
                  struct First first, struct First second, int end)
{
    if (pick == 1) return first.a[0];
    if (pick == 2) return second.a[0];
    return end;
}
