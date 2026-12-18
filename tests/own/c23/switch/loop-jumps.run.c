// N3220 6.8.7.3-4. Continue targets the for step. Each break exits its nearest construct.
int main(void) {
    int total = 0;
    int visits = 0;
    for (int i = 0; i < 4; ++i) {
        ++visits;
        if (visits > 4)
            return 1;
        switch (i) {
        case 0:
            continue;
        case 1:
            total += 2;
            break;
        case 2:
            while (total < 20) {
                total += 3;
                break;
            }
            total += 5;
            break;
        default:
            total += 7;
        }
        total += 1;
    }
    if (total != 20)
        return 2;
    return 0;
}
