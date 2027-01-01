static struct End *slot;
struct End { int code; };
extern struct End *slot;

int main(void)
{
    if (slot) return 1;
    return 0;
}
