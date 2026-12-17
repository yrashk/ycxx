// EXIT: 69
int compare_arms(int choose)
{
    return 61 + 3 * ((choose ? -1 : 1U) > 0)
        + 5 * ((choose ? -1 : 1U) == ~0U);
}

int main(void)
{
    return compare_arms(1);
}
