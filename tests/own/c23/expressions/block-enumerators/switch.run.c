// N3096 6.2.1, 6.7.2.2 and 6.8.4.2. Both the case and the store use the block constant.
// EXIT: 0
enum { Key = 5 };

void apply(int *p, int x)
{
    enum { Key = 2 };
    switch (x) {
    case Key:
        *p = Key;
        break;
    }
}

int main(void)
{
    int result = 17;
    apply(&result, 5);
    if (result != 17) return 1;
    apply(&result, 2);
    return result != 2;
}
