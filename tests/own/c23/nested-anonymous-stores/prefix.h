struct Entry { int prefix; int tail; };
struct Entry entry;
int main(void)
{
    entry.prefix = 7;
    return entry.prefix != 7;
}
