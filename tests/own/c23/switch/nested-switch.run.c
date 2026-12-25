// N3220 6.8.5.3p3-5 and 6.8.7.4p2. Labels belong to the closest switch.
static int choose(int x, int y) {
    int result = 0;
    switch (x) {
    case 1:
        switch (y) {
        case 1:
            result = 7;
            break;
        default:
            result = 2;
        }
        result += 3;
        break;
    default:
        result = 4;
    }
    return result;
}

int main(void) {
    if (choose(1, 1) != 10)
        return 1;
    if (choose(1, 3) != 5)
        return 2;
    if (choose(2, 1) != 4)
        return 3;
    return 0;
}
