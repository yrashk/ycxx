// N3096 6.7. The labels do not introduce separate block scopes.
void check(int key) {
    switch (key) {
    case 0:
        int n = 3;
        break;
    case 1:
        int n = 5; //! error:13
        break;
    }
}
