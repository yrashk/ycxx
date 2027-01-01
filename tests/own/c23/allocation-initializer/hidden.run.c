// N3096 6.2.1 and 6.5.3.4. The new pointer hides the outer integer before its initializer.
// PEER: size.c
// EXIT: 0
struct Pair { int x; int y; };
int p;
void *request(unsigned long);

int main(void)
{
    struct Pair *p = request(sizeof(*p));
    return p == 0;
}
