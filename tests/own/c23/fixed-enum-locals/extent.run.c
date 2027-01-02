// N3096 6.5.3.4. Neither uninitialized object is read.
// EXIT: 0
enum Width : short { Small };
typedef enum Width Measure;
enum Flag : int { Off };
int main(void)
{
    Measure unused;
    enum Flag flag;
    if (sizeof(unused) != sizeof(short)) return 1;
    return sizeof(flag) != sizeof(int);
}
