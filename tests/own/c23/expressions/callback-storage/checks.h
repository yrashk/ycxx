int adjust(int n)
{
    return 2 * n + 7;
}

int check(void)
{
    if (active != adjust || addressed != &adjust || active(11) != 29)
        return 1;
    if (!hidden || hidden == active || hidden != same_hidden)
        return 2;
    if (hidden(5) != -26 || same_hidden(-10) != -41)
        return 3;
    if (pending || zero || empty)
        return 4;
    pending = hidden;
    active = nullptr;
    if (pending(30) != -1 || addressed(19) != 45)
        return 5;
    return active != nullptr || zero != nullptr || empty != nullptr;
}
