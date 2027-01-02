// N3096 6.2.2 and 6.7.6.3. Each block independently declares both functions.
// PEER: block-pair-provider.c
// EXIT: 0
int main(void)
{
    {
        int lower(void), upper();
        if (lower() != 3) return 1;
        if (upper() != 14) return 2;
    }
    {
        int upper(void), lower();
        if (upper() != 25) return 3;
        if (lower() != 28) return 4;
    }
    return 0;
}
