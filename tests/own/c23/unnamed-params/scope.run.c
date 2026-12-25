// N3096 6.2.1 and 6.9.1p7. No prototype name hides the outer object in the body.
static int value = 42;
int read_value(int value, const int *p);

int read_value(int, const int *) {
    return value;
}

int main(void) {
    return read_value(13, nullptr) != 42;
}
