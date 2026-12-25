// EXIT: 29
int main(void)
{
    return _Generic((6u + 2u), int: 17, unsigned int: 29, default: 31);
}
