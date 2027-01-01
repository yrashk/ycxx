// [dcl.enum] and [basic.def.odr].
// EXIT: 0
enum State : short;
enum State : short { Cold = -5, Warm = 11 };
enum State current = Cold;
static enum State saved = Warm;
int main(void)
{
    if (current != -5) return 1;
    return saved != 11;
}
