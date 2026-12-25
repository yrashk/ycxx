// N3096 5.1.2.2.1 and 6.7.8. Equivalent types may use typedef names.
typedef int Count;
typedef char *Argument;

int main(Count size, Argument *list) {
    if (list[size] != nullptr) return 1;
    if (size > 0) {
        Argument name = list[0];
        if (name == nullptr) return 2;
        char saved = name[0];
        name[0] = 'X';
        if (list[0][0] != 'X') return 3;
        name[0] = saved;
    }
    return 0;
}
