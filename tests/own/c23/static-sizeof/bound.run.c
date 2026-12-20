// N3096 6.6 and 6.7.6.2. Earlier automatic and file objects supply constant sizes.
unsigned short input[4];
int main(void) {
    int temp[3];
    static unsigned int lengths[sizeof temp / sizeof temp[0]] = {
        sizeof input / sizeof input[0], sizeof temp / sizeof temp[0]
    };
    if (sizeof lengths != 3 * sizeof(unsigned int)) return 1;
    return lengths[0] != 4 || lengths[1] != 3 || lengths[2] != 0;
}
