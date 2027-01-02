// [class.union] and [class.copy.assign]. The first store starts the lifetime of code.
// EXIT: 0
union Sample { unsigned char byte; int code; };
int main()
{
    Sample src = { 3 };
    Sample dst = { 7 };
    src.code = -1031;
    dst = src;
    src.code = 13;
    return dst.code != -1031;
}
