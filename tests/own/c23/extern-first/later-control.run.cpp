// [basic.link]. A namespace-scope declaration precedes the definition.
extern int count;
static void bump() {
    count += 3;
}

int count = 7;

int main() {
    bump();
    return count != 10;
}
