int single(int);
int adjusted(int *);
int inherited(int);

int imported(int n) { return n + 13; }
int read_value(int *p) { return p[2] - p[1]; }

int main(void)
{
    int values[3] = {5, 7, 19};
    if (single(-3) != 10) return 1;
    if (adjusted(values) != 25) return 2;
    return inherited(-7) != -23;
}
