// N3220 6.5.2.1 and 6.7.3.4. Distinct enums can each be compatible with unsigned char.
enum Red : unsigned char { red };
enum Blue : unsigned char { blue };
int bad(void) {
    return _Generic(red, enum Blue: 1); //! error:21
}
