// N3096 6.5.1.1. The inner callback takes no arguments.
void notify(int poll(void));
int bad(void)
{
    return _Generic(&notify, void (*)(int (*)(int)): 1);
}
//! error@5:21
