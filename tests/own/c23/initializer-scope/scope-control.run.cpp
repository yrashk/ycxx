// [basic.scope.pdecl] and [expr.sizeof]. Only the declared types are needed.
typedef unsigned char Byte;
int self = sizeof self;
int data[3] = {7, 11, 17}, count = sizeof data / sizeof data[0];
int low = (Byte)297;

int main() {
    if (self != sizeof(int) || count != 3) return 1;
    return low != 41 || data[count - 1] != 17;
}
