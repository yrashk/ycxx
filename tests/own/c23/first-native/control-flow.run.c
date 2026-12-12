int main(void) {
    int sum = 0;
    for (int i = 0; i < 6; ++i) {
        if (i == 1)
            continue;
        if (i == 4)
            break;
        sum += i;
    }
    if (sum != 5)
        return 1;

    while (sum < 8)
        sum += 1;

    switch (sum) {
    case 8:
        return 0;
    default:
        return 2;
    }
}
