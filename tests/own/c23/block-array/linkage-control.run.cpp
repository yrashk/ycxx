// [basic.link]. A namespace-scope redeclaration retains internal linkage.
static int data[2] = {3, 5};
extern int data[2];

int main() {
    data[0] += data[1];
    return data[0] != 8;
}
