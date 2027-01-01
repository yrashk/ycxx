struct Pair { int x; int y; };
static Pair first;
static Pair second = {11, 13};
static int fail_at, requests, releases;

extern "C" int copy();
extern "C" Pair *acquire()
{
    if (++requests == fail_at) return nullptr;
    return requests == 1 ? &first : &second;
}

extern "C" void release(Pair *p)
{
    if (p == &first) releases += 1;
    else if (p == &second) releases += 4;
    else releases += 16;
}

int main()
{
    fail_at = 1;
    if (copy() != 1 || requests != 1 || releases != 0) return 1;
    fail_at = 2;
    requests = 0;
    if (copy() != 2 || requests != 2 || releases != 1) return 2;
    fail_at = 0;
    requests = releases = 0;
    if (copy() != 0 || requests != 2 || releases != 5) return 3;
    return first.x != 11 || first.y != 13;
}
