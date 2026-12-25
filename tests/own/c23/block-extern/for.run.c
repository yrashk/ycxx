// N3096 6.8.5. The for declaration refers to the existing object in C23.
static int index_value = 1;

int main(void) {
    int sum = 0;
    for (extern int index_value; index_value < 4; ++index_value) {
        sum += index_value;
    }
    return sum != 6 || index_value != 4;
}
