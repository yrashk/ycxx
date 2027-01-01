struct End *slot;
struct End { int code; };
extern struct End *slot;

int main(void)
{
    if (!slot) return 0;
    return 1;
}
