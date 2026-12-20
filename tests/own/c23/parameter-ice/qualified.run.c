// N3096 6.7.6.3. Pointer qualification disappears from the signature.
typedef unsigned int Count;
void copy(const int *input, int *output);

void copy(const int input[(Count)2 + 1], int output[const (int)3]) {
    output[0] = input[2];
    output[2] = input[0];
}

int main(void) {
    const int source[] = {11, 13, 17};
    int target[3] = {};
    copy(source, target);
    return target[0] != 17 || target[1] || target[2] != 11;
}
