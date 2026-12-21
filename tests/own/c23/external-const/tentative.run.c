// N3096 6.9.2. A later initializer supersedes the tentative definition.
const int data[2], empty[3];
extern const int empty[];
const int data[] = {5, 9};

int main(void) {
    if (data[0] != 5 || data[1] != 9) return 1;
    return empty[0] || empty[1] || empty[2];
}
