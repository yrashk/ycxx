static int combine(int quotient, int remainder) {
    return quotient * 3 + remainder;
}

int main(void) {
    unsigned int zero = 0u;
    unsigned int wrapped = zero - 1u;
    int numerator = -17;
    int denominator = 5;
    int quotient = numerator / denominator;
    int remainder = numerator % denominator;

    if (wrapped != ~0u || wrapped <= zero)
        return 1;
    if (quotient != -3 || remainder != -2)
        return 2;
    if (combine(quotient, remainder) != -11)
        return 3;
    return 0;
}
