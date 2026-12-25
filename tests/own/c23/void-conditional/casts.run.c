// N3096 6.3.2.2 and 6.5.4. Repeated casts discard the result of one update.
int main(void) {
    int left = 0;
    int right = 2;
    left ? (void)right++ : (void)(void)++left;
    left ? (void)(void)++right : (void)left++;
    return left != 1 || right != 3;
}
