// N3096 6.7.5. A block definition cannot request alignment on a bit-field.
int bad(void)
{
    union Slot { alignas(8) unsigned int bits : 3; };
    return 0;
}
//! error[ycxx]@4:18
//! error[gcc]@4:42
//! error[clang]@4:18
