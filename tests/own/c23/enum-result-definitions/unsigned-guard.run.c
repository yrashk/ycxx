// N3096 6.3.1.8 and 6.5.9. The signed enum promotes to int before the unsigned comparison.
// EXIT: 0
enum Status { Failed = -1, Ready = 2 };
enum Status attempt(int);
enum Status attempt(int code) { return code; }
int main(void)
{
    if (attempt(Failed) == 4294967295U) return 0;
    return 1;
}
