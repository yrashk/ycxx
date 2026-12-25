// [stmt.dcl]. A jump may bypass a scalar declaration with vacuous initialization.
static int choose(int key) {
    switch (key) {
    case 0:
        int value;
        value = 3;
        return value;
    default:
        value = 7;
        return value;
    }
}

int main() {
    return choose(0) != 3 || choose(1) != 7;
}
