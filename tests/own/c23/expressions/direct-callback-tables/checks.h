int first(int n)
{
    return n + 23;
}

int second(int n)
{
    return n - 11;
}

int check(void)
{
    if (table[0] != first || table[1] || table[2] != second || empty[0] || empty[1])
        return 1;
    if (global_step(0, 7) != 30 || global_step(2, 7) != -4)
        return 2;
    if (locked[0] != second || locked[1] != first || fixed_step(0, 12) != 1 || fixed_step(1, 12) != 35)
        return 3;
    table[1] = first;
    table[0] = second;
    if (global_step(0, 15) != 4 || global_step(1, 15) != 38)
        return 4;
    if (local_step(first, 0, 4) != 27 || local_step(first, 1, 4) != -7)
        return 5;
    if (local_fixed(0, 4) != -7 || local_fixed(1, 4) != 27)
        return 6;
    return local_step(second, 0, 4) != -7;
}
