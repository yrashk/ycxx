// N3096 6.6 and 6.7.10. An empty pointer element holds a null pointer.
static int values[2] = {3, 7};
static int *slots[] = {{}, {&values[1],}, {nullptr}};

int main(void) {
    int local = 11;
    int *items[3] = {{&local}, {}, {slots[1],}};
    if (slots[0] || slots[2] || items[1]) return 1;
    if (*items[0] != 11 || *items[2] != 7) return 2;
    *items[2] = 17;
    return values[1] != 17;
}
