// [dcl.link]. Verify the same externally linked objects from another unit.
extern "C" {
extern const int weights[2];
extern const char letters[3];
extern const char label[4];
extern const unsigned short zeros[2];
const int *published();
}

int main() {
    if (published() != weights || weights[0] != 7 || weights[1] != -3) return 1;
    if (letters[0] != 'a' || letters[1] != 'b' || letters[2]) return 2;
    if (label[0] != 't' || label[2] != 'g' || label[3]) return 3;
    return zeros[0] || zeros[1];
}
