// N3096 6.2.1 and 6.5.2.3. The same spelling selects members at different offsets.
// EXIT: 0
struct Public {
    int prefix;
    int count;
};
struct Local {
    int count;
    int suffix;
};

struct Public state = { 11, 23 };

int inspect(void) {
    if (state.count != 23)
        return 1;
    struct Local state = { 35, 47 };
    if (state.count != 35)
        return 2;
    if (state.suffix != 47)
        return 3;
    return 0;
}

int main(void) {
    if (inspect() != 0)
        return 4;
    return state.count != 23;
}
