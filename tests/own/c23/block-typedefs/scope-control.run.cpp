// [basic.scope.block], [dcl.typedef]. The inner declaration hides a value.
int main() {
    typedef unsigned char Byte;
    typedef Byte Byte;
    int size = 17;
    {
        typedef short size;
        size n = (Byte)257;
        if (sizeof(size) != 2 || n != 1) return 1;
    }
    return size != 17;
}
