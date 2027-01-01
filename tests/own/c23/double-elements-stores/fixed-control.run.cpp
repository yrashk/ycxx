// [expr.sub] and [conv.fpint]. Model the three available elements with a fixed array.
// EXIT: 0
struct Packet { int tag; double d[3]; };

int put(Packet *p, int i)
{
    p->d[i++] = 42;
    return i;
}

int main()
{
    Packet item = {17, {11., 13., 19.}};
    if (put(&item, 1) != 2 || item.tag != 17) return 1;
    return item.d[0] != 11. || item.d[1] != 42. || item.d[2] != 19.;
}
