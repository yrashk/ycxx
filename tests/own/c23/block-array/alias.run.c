// N3096 6.7.8. Both declaration forms name the same complete object.
typedef int Row[3];
typedef Row Triple;
int data[3] = {2, 5, 9};

int main(void) {
    extern Triple data;
    extern int data[3];
    if (sizeof data != sizeof(Triple)) return 1;
    data[2] -= data[0];
    return data[2] != 7;
}
