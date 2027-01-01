extern struct End *slot;
struct End { int code; };
struct End *slot;

int main(void)
{
    return slot != 0;
}
