int main(void) {
    unsigned int weights[6] = { [3] = 47U, 53U, [1] = 31U };

    if (weights[0] != 0U || weights[1] != 31U || weights[2] != 0U)
        return 1;
    return weights[3] != 47U || weights[4] != 53U || weights[5] != 0U;
}
