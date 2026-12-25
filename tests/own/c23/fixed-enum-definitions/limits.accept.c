// N3096 6.7.2.2p3,11. Representability depends on the fixed type, including above INT_MAX.
enum SignedByte : signed char { cold = -128, next, warm = 127 };
enum Mask : unsigned int { first = 1U << 31, last = 0xffffffffU };
enum Wide : unsigned long long { before = 0xfffffffffffffffeULL, maximum };
