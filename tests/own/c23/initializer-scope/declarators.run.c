// N3096 6.2.1p7. The name is visible before its own initializer.
int self = sizeof self;
unsigned int items[4], bytes = sizeof items, width = sizeof bytes;
int single = 13, total = sizeof single + sizeof total;

int main(void) {
    if (self != sizeof(int) || total != 2 * sizeof(int)) return 1;
    if (bytes != 4 * sizeof(unsigned int) || width != sizeof(unsigned int)) return 2;
    return single != 13;
}
