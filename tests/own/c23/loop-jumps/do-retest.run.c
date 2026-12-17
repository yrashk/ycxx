// N3220 6.8.6.3 and 6.8.7.3. A continue on the last trip still tests the condition.
int main(void) {
    int trips = 0;
    int total = 0;
    do {
        ++trips;
    } while (0);
    if (trips != 1)
        return 1;
    do {
        ++trips;
        if (trips > 4)
            return 2;
        if (trips == 4)
            continue;
        total += trips;
    } while (trips < 4);
    if (total != 5)
        return 3;
    return 0;
}
