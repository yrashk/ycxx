// [basic.link], [dcl.link]. The declarations denote the same C function.
// PEER: block-provider.c
// EXIT: 0
extern "C" int advance(void);
int before() { return advance(); }

extern "C" int advance();
int after() { return advance(); }

int main()
{
    if (before() != 3) return 1;
    if (after() != 6) return 2;
    return before() != 9;
}
