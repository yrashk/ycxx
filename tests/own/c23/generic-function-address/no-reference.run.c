// N3096 6.5.1.1 and 6.5.3.2. Neither declared function has a definition.
// EXIT: 0
void notify(int poll(void));
int apply(int f(int), int);
int main(void)
{
    if (_Generic(&notify, void (*)(int (*)(void)): 1, default: 0) != 1) return 1;
    return _Generic(&apply, int (*)(int (*)(int), int): 0, default: 2);
}
