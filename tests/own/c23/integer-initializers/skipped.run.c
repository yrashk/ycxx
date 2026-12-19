// N3096 §§6.6, 6.5.13–15. No division by zero is evaluated.
int no = 0 && (1 / 0);
int yes = 5 || (1 / 0);
const int positive = 1 ? 37 : (1 / 0);
static int negative = 0 ? (1 / 0) : -9;

int main(void) {
    if (no != 0 || yes != 1) return 1;
    if (positive != 37 || negative != -9) return 2;
    return 0;
}
