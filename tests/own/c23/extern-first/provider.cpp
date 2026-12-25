// [dcl.link]. Share an integer and its address with the C consumer.
extern "C" {
int total = 5;
int *source = &total;

int observe() {
    return total++;
}
}
