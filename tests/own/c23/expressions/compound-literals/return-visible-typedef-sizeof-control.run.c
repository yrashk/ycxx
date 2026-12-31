// WG14 N3096 6.2.1, 6.5.3.4, 6.5.8 and 6.7.8.
// EXIT: 1

typedef char LiteralByte;

int main(void)
{
    return sizeof(LiteralByte) < sizeof(int);
}
