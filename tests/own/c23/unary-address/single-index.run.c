// N3096 6.5.3.2p3. The implied indirection disappears and the index call still occurs once.
static int index_once(int *calls) {
    calls[0] += 1;
    return 1;
}

int main(void) {
    int calls[] = {0};
    int values[] = {11, 19, 41};
    int *p = &values[index_once(calls)];
    if (calls[0] != 1)
        return 1;
    if (*p != 19)
        return 2;
    return 0;
}
