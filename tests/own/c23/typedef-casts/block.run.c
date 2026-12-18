// N3220 §§6.2.1, 6.5.2, 6.5.5. The cast interpretation returns after the block.
typedef unsigned int Width;

int main(void) {
    int n = 5;
    if ((Width) + n != 5) return 1;
    {
        int Width = 12;
        if ((Width) + n != 17) return 2;
    }
    if ((Width) + n != 5) return 3;
    return 0;
}
