// N3096 §§6.2.1, 6.2.2p6. The outer name becomes visible again after the block.
int update(int inner) {
    static int total = 10;
    total = total + 1;
    if (inner) {
        static int total = 20;
        total = total + 3;
        if (total == 23) return total;
    }
    return total;
}

int main(void) {
    if (update(1) != 23) return 1;
    if (update(0) != 12) return 2;
    if (update(1) != 13) return 3;
    return 0;
}
