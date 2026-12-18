// N3096 6.3.2.1p2 and 6.9.2p2. Read both a tentative and an initialized object.
int inactive;
int active = -7;

int main(void) {
    if (inactive)
        return 1;
    if (active)
        return 0;
    return 2;
}
