// N3096 6.8.4.2 and 6.8.5.1. A subsequent iteration reaches the declaration.
static int inspect(int key) {
    int visits = 0;
    int starts = 0;
    int sum = 0;
    switch (key) {
    case 0:
        while (visits < 2) {
            int n = ++starts;
        case 1:
            n = 5;
            sum += n;
            ++visits;
        }
    }
    return 100 * starts + sum;
}

int main(void) {
    if (inspect(0) != 210) return 1;
    return inspect(1) != 110;
}
