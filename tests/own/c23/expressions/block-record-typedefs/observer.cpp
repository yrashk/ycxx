extern "C" int completed(int);
extern "C" int pair_sum(int);
extern "C" int choice(int);
extern "C" int restore(int);

int main()
{
    if (completed(-17) != -17) return 1;
    if (pair_sum(19) != 26) return 2;
    if (choice(-23) != -23) return 3;
    if (restore(29) != 53 || restore(-31) != -7) return 4;
    return 0;
}
