struct Pair { int x; int y; };
struct Pair *slot;
extern struct Pair *other;
static struct Pair first;
static struct Pair second;
static int calls;

void *request(unsigned long n)
{
    ++calls;
    if (n != sizeof first + 64) return 0;
    return &first;
}

struct Pair *typed(void)
{
    ++calls;
    return &second;
}

int verify(void)
{
    return calls != 2 || other != &first || slot != &second;
}
