static int calls;

int observe(union Token item)
{
    ++calls;
    if (item.second != 74603) return 1;
    item.second = 83;
    return item.second != 83;
}

int main(void)
{
    union Token first;
    first.first = 97;
    if (read_first(first) != 97) return 1;
    if (update(&first, -69371) != -69371 || first.first != -69371) return 2;
    Alias second;
    second.second = 74603;
    if (peek(&second) != 74603 || read_second(second) != 74603) return 3;
    if (relay(second) || calls != 1) return 4;
    return second.second != 74603 || first.first != -69371;
}
