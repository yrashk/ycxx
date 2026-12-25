// N3096 6.7.8 and 6.7.10. Exercise the array typedef in an object declaration.
typedef int Number, *Cursor, Pair[2];
int main(void) {
    Pair pair = {6, 7};
    Cursor cursor = pair;
    Number result = cursor[0] * cursor[1];
    return result != 42;
}
