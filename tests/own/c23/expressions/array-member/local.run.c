// N3220 6.3.2.1 and 6.5.3.4. Taking the first element's address reads no stored value.
// EXIT: 0
struct Buffer { int items[3]; };

int local(void)
{
    struct Buffer b;
    int *a = b.items;
    return a != 0;
}

int main(void)
{
    return local() != 1;
}
