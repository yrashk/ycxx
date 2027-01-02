// N3096 6.2.1 and 6.5.1.1. The address belongs to the parameter.
void notify(int poll(void));
int bad(int notify)
{
    return _Generic(&notify, void (*)(int (*)(void)): 1);
}
//! error@5:21
