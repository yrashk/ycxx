static int class(int template) {
    return template + 2;
}

int main(void) {
    int and = 5;
    return class(and) == 7 ? 0 : 1;
}
