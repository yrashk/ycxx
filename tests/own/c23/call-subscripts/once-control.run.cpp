// [expr.sub], [expr.ass] and [expr.post.incr]. Each operand runs once.
static int *view(int *data, int *calls) {
    *calls += 1;
    return data;
}

int main() {
    int data[2] = {17, 8};
    int calls = 0;
    int index = 0;
    view(data, &calls)[index++] += 25;
    view(data, &calls)[index++]--;
    if (calls != 2 || index != 2) return 1;
    return data[0] != 42 || data[1] != 7;
}
