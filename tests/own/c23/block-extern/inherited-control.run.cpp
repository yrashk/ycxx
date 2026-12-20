// [basic.link]. The block declaration refers to the visible internal object.
static int counter = 3;

static void change() {
    extern int counter;
    counter += 7;
}

int main() {
    change();
    return counter != 10;
}
