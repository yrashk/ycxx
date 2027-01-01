static int expected;
static int counts;
static int bytes;

int inspect_count(union Count *p)
{
    ++counts;
    return p->value != expected;
}

int inspect_byte(union Byte *p)
{
    ++bytes;
    return p->code != (unsigned char)expected;
}

int main(void)
{
    if (cleared() || counts != 1) return 1;
    expected = -11;
    if (positional(-4) || counts != 2) return 2;
    expected = 30;
    if (designated(17) || counts != 3) return 3;
    expected = -2;
    if (converted(expected) || bytes != 1) return 4;
    expected = 269;
    if (converted(expected) || bytes != 2) return 5;
    return 0;
}
