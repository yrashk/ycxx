// N3220 6.3.2.1 and 6.5.4.4. Neither the array nor its parenthesized form decays.
int main(void) {
    int values[] = {4, 8, 15};
    char label[11] = "abc";
    if (sizeof values != 3 * sizeof(int))
        return 1;
    if (sizeof (values) != 3 * sizeof values[0])
        return 2;
    if (sizeof label != 11)
        return 3;
    return 0;
}
