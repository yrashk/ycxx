// [class.copy.assign] A fixed record with the same named prefix.
// EXIT: 0
struct Prefix { int id; unsigned char tag; };

int copy_prefix(Prefix *dst, const Prefix *src)
{
    *dst = *src;
    return 0;
}

int main()
{
    const Prefix src{71, 89};
    Prefix dst{19, 23};
    return copy_prefix(&dst, &src) || dst.id != 71 || dst.tag != 89;
}
