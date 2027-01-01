// N3096 6.2.1, 6.5.1.1 and 6.5.3.4. A parameter temporarily hides the enum object.
// EXIT: 0
enum Drift : short { Behind = -23, Ahead = 41 };
enum Drift lag = Behind;
typedef enum Drift Offset;
int inside(int lag) { return _Generic(lag, Offset: 1, int: 2); }
int outside(void) { return _Generic(lag, Offset: 3, int: 4); }
int main(void)
{
    if (inside(0) != 2) return 1;
    if (outside() != 3) return 2;
    return sizeof(lag) != sizeof(short);
}
