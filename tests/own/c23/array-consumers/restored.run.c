// N3096 6.2.1 and 6.5.3.4. A local object hides the type until block exit.
typedef unsigned char Text[19];

int main(void) {
    if (sizeof(Text) != 19) return 1;
    {
        short Text = 7;
        if (sizeof(Text) != sizeof(short)) return 2;
    }
    return sizeof(Text) != 19;
}
