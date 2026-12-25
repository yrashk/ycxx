// EXIT: 53
int select_value(int divisor)
{
    return _Generic((21 / divisor), unsigned int: 47 / divisor, int: 53);
}

int main(void)
{
    return select_value(0);
}
