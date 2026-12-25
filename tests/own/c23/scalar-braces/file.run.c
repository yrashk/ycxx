// N3096 6.3.1.2-3 and 6.7.10. Native targets have eight-bit bytes.
int left = {-7}, middle = {}, right = {2 * 9,};
static unsigned char byte = {-1,};
bool active = {256};

int main(void) {
    if (left != -7 || middle || right != 18) return 1;
    return byte != 255 || !active;
}
