// EXIT: 21
int main(void)
{
    return 20 + (_Generic(4u, int: -1, unsigned int: 0u - 1u, default: 0) > 0);
}
