// N3096 6.5.16.1 and [class.copy.assign]. Assign across different active members.
union Sample { unsigned char byte; int code; };
int main(void)
{
    union Sample src = { .code = -1031 };
    union Sample dst = { .byte = 7 };
    dst = src;
    src.code = 13;
    return dst.code != -1031;
}
