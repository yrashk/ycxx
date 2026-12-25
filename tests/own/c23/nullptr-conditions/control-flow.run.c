// N3096 6.2.5p26 and 6.8.4-5. The do body runs once before its condition.
int main(void) {
    int visits = 0;
    if (nullptr) return 1;
    while (nullptr) return 2;
    for (int i = 0; nullptr; ++i) return 3;
    do {
        ++visits;
        if (visits > 1) return 4;
    } while (nullptr);
    return visits != 1;
}
