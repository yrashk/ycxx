// N3096 6.2.1. A skipped declaration still hides the outer name up to block end.
static int inspect(int key) {
    int value = 3;
    int result = 0;
    switch (key) {
    case 0:
        int value = 7;
        result = value;
        break;
    case 1:
        value = 11;
        result = value;
        break;
    }
    return 10 * result + value;
}

int main(void) {
    if (inspect(0) != 73) return 1;
    return inspect(1) != 113;
}
