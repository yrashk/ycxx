// N3096 6.7.2.2p18, 6.7.10 and 6.9.2.
// EXIT: 0
enum State : int;
enum State : int { Cold = -5, Warm = 11 };
enum State current = Cold;
int main(void)
{
    return current != -5;
}
