// N3220 6.6p8 and 6.7.3.3p3. Evaluate the closed expression before checking the bound.
typedef unsigned char Byte;
#define FIRST ((Byte)(256 + 253))
enum Channel : unsigned char { low = FIRST, middle, high, reset = 1 ? 7 : 300 };
