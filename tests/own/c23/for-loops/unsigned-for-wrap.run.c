// N3220 6.2.5p11, 6.5.3.5, 6.5.4.1 and 6.8.6.4.
int main(void) {
    unsigned i = 0u;
    int trips = 0;
    --i;
    for (; i != 1u; i++)
        ++trips;
    if (trips != 2)
        return 1;
    for (i = 0u; i != 0u - 1u; --i)
        trips++;
    if (trips != 3)
        return 2;
    return 0;
}
