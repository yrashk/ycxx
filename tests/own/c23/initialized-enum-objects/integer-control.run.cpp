// [dcl.enum] and [basic.def.odr].
// EXIT: 0
enum State : int;
enum State : int { Cold = -5, Warm = 11 };
enum State current = Cold;
int main(void)
{
    return current != -5;
}
