// [dcl.enum] and [basic.def.odr].
// EXIT: 0
enum hue { White, Red = 7, Blue };
enum hue current = Blue;
static enum hue saved = Red;
int main(void)
{
    if (current != 8) return 1;
    return saved != 7;
}
