extern "C" {
#include "api.h"

int advance(int n) { return 3 * n + 1; }
int retreat(int n) { return n - 17; }

static int calls;

int inspect(Action *direct, Action *omitted, Action *empty, Action *cleared, Action *replaced)
{
    int n = ++calls == 1 ? 23 : -5;
    if (direct->step != advance || direct->tag != n || direct->bias != 11) return 1;
    if (omitted->step || omitted->tag || omitted->bias != n) return 2;
    if (empty->step || empty->tag != 7 || empty->bias) return 3;
    if (cleared->step || cleared->tag || cleared->bias != 19) return 4;
    if (replaced->step != retreat || replaced->tag != -3 || replaced->bias != n) return 5;
    if (direct->step(n) != 3 * n + 1 || replaced->step(n) != n - 17) return 6;
    return 0;
}
}

int main()
{
    int status = submit(23);
    if (status) return status;
    status = submit(-5);
    if (status) return status;
    return calls != 2;
}
