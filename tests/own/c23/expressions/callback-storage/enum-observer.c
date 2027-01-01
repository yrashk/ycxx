typedef int (*Action)(int);
extern Action plain;
extern Action grouped;
extern Action table[3];

int adjust(int n)
{
    return n + 1;
}

int main(void)
{
    if (plain || grouped)
        return 1;
    if (table[0] || table[2])
        return 2;
    return table[1] != adjust || table[1](4) != 5;
}
