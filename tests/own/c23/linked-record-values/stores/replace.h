// N3096 6.2.1 and 6.5.16.1. Restore the global destination after a nested local.
union Cell { int value; unsigned int bits; };
union Cell target = { 11 };
union Cell replacement = { -17 };
void update(void) { target = replacement; }
int main(void)
{
    {
        union Cell target = { 41 };
        target = replacement;
        if (target.value != -17) return 1;
    }
    if (target.value != 11) return 2;
    update();
    return target.value != -17;
}
