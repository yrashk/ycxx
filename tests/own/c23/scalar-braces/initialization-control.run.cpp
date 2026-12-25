// [dcl.init.list]. The pointer refers to the same object after a write.
int value = {7,};

int main() {
    int *p = {&value};
    int first = {*p}, zero = {};
    *p = 11;
    return first != 7 || zero || value != 11;
}
