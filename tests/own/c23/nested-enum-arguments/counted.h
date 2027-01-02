// N3096 6.5.2.2 and 6.8.6.4. Each counted call must execute exactly once.
enum Delta : short { Bottom = -32768, Peak = 32767 };
typedef enum Delta Change;
int visits;
Change counted(enum Delta n)
{
    visits = visits + 1;
    return n;
}
int widen(Change value) { return value; }
int main(void)
{
    if (widen(counted(Bottom)) != -32768) return 1;
    if (visits != 1) return 2;
    if (widen(counted(counted(Peak))) != 32767) return 3;
    return visits != 3;
}
