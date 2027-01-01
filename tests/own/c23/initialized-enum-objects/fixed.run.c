// N3096 6.7.2.2p18, 6.7.10 and 6.9.2.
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
