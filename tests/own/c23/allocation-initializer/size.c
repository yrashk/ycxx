struct Pair { int x; int y; };
static struct Pair pair;
void *request(unsigned long n)
{
    if (n != sizeof pair) return 0;
    return &pair;
}
