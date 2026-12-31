extern "C" void measure(int *, int *);
extern "C" int restore(int);

int main()
{
    int inside = 0;
    int outside = 0;
    measure(&inside, &outside);
    if (inside != 7 || outside != 3) return 1;
    if (restore(19) != 12) return 2;
    return restore(-8) != -15;
}
