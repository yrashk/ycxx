// N3096 6.8.4.2 and 6.8.5.3. Enter the body once without the for initializer.
static int inspect(int key) {
    int starts = 0;
    int visits = 0;
    int sum = 0;
    switch (key) {
    case 0:
        for (int i = ++starts; i < 3; ++i) {
            ++visits;
        case 1:
            if (visits == 0) i = 1;
            sum += i;
        }
    }
    return 100 * starts + 10 * visits + sum;
}

int main(void) {
    if (inspect(0) != 123) return 1;
    return inspect(1) != 13;
}
