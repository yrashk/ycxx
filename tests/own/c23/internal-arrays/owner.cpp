// [dcl.link]. Export an independent array with the same spelling.
extern "C" {
int slots[2] = {6, 7};

int *external_slots() {
    return slots;
}
}
