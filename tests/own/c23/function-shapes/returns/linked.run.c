// N3096 6.2.7, 6.3.2.3 and 6.7.6.3.
// PEER: factory.c
// EXIT: 0
int (*select_poll(int))();
int main(void)
{
    int (*pending)(void) = select_poll(0);
    if (pending) return 1;
    return select_poll(1)() != 29;
}
