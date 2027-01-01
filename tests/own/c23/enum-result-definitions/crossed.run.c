// N3096 6.2.7 and 6.7.6.3. Compose parameter and result independently in both orders.
// EXIT: 0
enum Delta { Back = -7, Next = 11 };
enum Delta forward(int);
int forward(enum Delta value) { return value; }
enum Delta reverse(int value) { return value; }
int reverse(enum Delta);
int main(void)
{
    if (forward(Back) != -7) return 1;
    return reverse(11) != 11;
}
