// EXIT: 37
int main(void)
{
    return _Generic(7ULL, unsigned int: 4, int: 7, default: 31 + 6);
}
