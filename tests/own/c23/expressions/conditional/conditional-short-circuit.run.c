// EXIT: 49
int guarded_choice(int choice, int bound)
{
    return (choice ? 11 : 10 / bound) + 2 * (!choice ? 10 / bound : 19);
}

int main(void)
{
    return guarded_choice(1, 0);
}
