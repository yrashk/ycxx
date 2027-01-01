// N3096 6.7.2.2p18, 6.7.10 and 6.9.2.
// EXIT: 0
enum hue { White, Red = 7, Blue };
enum hue current = Blue;
static enum hue saved = Red;
int main(void)
{
    if (current != 8) return 1;
    return saved != 7;
}
