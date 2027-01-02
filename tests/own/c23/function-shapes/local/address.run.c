// N3096 6.5.3.2 and 6.5.2.2.
// EXIT: 0
int sample(void) { return 41; }
int main(void)
{
    int (*read)(void);
    read = &sample;
    return (*read)() != 41;
}
