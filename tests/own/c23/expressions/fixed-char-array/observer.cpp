extern "C" {
extern const char fixed_exact[3];
extern const char fixed_twin[3];
extern const char fixed_padded[7];
extern const char fixed_empty[2];
extern const char fixed_inferred[2];

extern const char cpp_padded[7];
const char cpp_padded[7] = "QZ";
extern const char cpp_terminated[4];
const char cpp_terminated[4] = "red";
extern const char cpp_high[3];
const char cpp_high[3] = "\200\377";
}

int main()
{
    if (fixed_exact[0] != 'r' || fixed_exact[1] != 'e' || fixed_exact[2] != 'd' ||
        fixed_twin[0] != 'r' || fixed_twin[1] != 'e' || fixed_twin[2] != 'd')
        return 1;
    const char *volatile first = fixed_exact;
    const char *volatile second = fixed_twin;
    if (first == second)
        return 2;
    if (fixed_padded[0] != 'Q' || fixed_padded[1] != 'Z' ||
        fixed_padded[2] != 0 || fixed_padded[3] != 0 || fixed_padded[4] != 0 || fixed_padded[5] != 0 || fixed_padded[6] != 0)
        return 3;
    if (fixed_empty[0] != 0 || fixed_empty[1] != 0 ||
        fixed_inferred[0] != 'S' || fixed_inferred[1] != 0)
        return 4;
    for (int i = 0; i != 7; ++i)
        if (static_cast<unsigned char>(fixed_padded[i]) != static_cast<unsigned char>(cpp_padded[i]))
            return 5;
    for (int i = 0; i != 3; ++i)
        if (static_cast<unsigned char>(fixed_exact[i]) != static_cast<unsigned char>(cpp_terminated[i]))
            return 6;
    if (cpp_terminated[3] != 0)
        return 7;
    return static_cast<unsigned char>(cpp_high[0]) != 0x80 || static_cast<unsigned char>(cpp_high[1]) != 0xff || cpp_high[2] != 0;
}
