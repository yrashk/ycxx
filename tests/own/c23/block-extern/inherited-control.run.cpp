// [basic.link]. Redeclare the internal object at namespace scope.
static int counter = 3;
extern int counter;

static void change() {
    counter += 7;
}

int main() {
    change();
    return counter != 10;
}
