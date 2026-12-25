// N3220 6.8.6.4 and 6.8.7.3-4. Continue executes the step and break skips it.
int main(void) {
    int i = 0;
    int visits = 0;
    int total = 0;
    for (; i < 7; ++i) {
        ++visits;
        if (visits > 5)
            return 1;
        if (i == 1)
            continue;
        if (i == 4)
            break;
        total += i;
    }
    if (i != 4)
        return 2;
    if (visits != 5)
        return 3;
    if (total != 5)
        return 4;
    return 0;
}
