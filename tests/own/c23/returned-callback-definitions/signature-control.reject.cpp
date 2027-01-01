// [stmt.return] and [conv.func]. The function pointer types differ in arity.
int combine(int, int);
int (*pick(void))(int)
{
    return combine; //! error
}
