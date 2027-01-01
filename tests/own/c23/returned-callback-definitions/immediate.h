typedef int (*Action)(int);
Action choose(int);

int increment(int n) { return n + 1; }
int decrement(int n) { return n - 1; }

int (*choose(int index))(int)
{
    if (index) return increment;
    return decrement;
}

int apply(int index, int n)
{
    int result = choose(index++)(n);
    return result + index;
}

int main(void)
{
    if (apply(0, 13) != 13) return 1;
    return apply(2, 13) != 17;
}
