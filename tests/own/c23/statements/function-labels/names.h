typedef int Exit;

static int choose(int finish) {
    if (finish) goto finish;
    finish = 17;
finish:
    return finish;
}

static int increment(int x) {
    Exit finish = x;
    goto finish;
    return -1;
finish:
    ++finish;
    if (finish > 0) goto Exit;
    return 0;
Exit:
    return finish;
}

int main(void) {
    if (choose(0) != 17 || choose(23) != 23) return 1;
    return increment(3) != 4 || increment(-3) != 0;
}
