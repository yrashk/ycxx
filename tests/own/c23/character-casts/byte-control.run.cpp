// [expr.reinterpret.cast] and [basic.lval]. Access the first byte of an integer.
int main() {
    unsigned int value = 0;
    unsigned char *bytes = reinterpret_cast<unsigned char *>(&value);
    *bytes = 0;
    return value != 0 || *bytes != 0;
}
