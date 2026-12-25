// EXIT: 58
int select_tree(int first, int branch, int alternate)
{
    return 20 + (first || branch ? 30 : 5)
        + (first ? branch ? 6 : 8 : alternate ? 13 : 17);
}

int main(void)
{
    return select_tree(1, 0, 1);
}
