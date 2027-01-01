extern "C" {
typedef int (*Action)(int);
int twice(int);
Action pick(int);
Action zero(void);
}

int main()
{
    if (pick(0) != nullptr || zero() != nullptr) return 1;
    Action selected = pick(1);
    if (selected != twice) return 2;
    return selected(13) != 26;
}
