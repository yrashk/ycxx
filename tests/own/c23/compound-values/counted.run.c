// N3096 §6.5.16.2p4. Independent call counts impose no operand order.
int index_calls;
int value_calls;

int index_of_target(void) {
    index_calls++;
    return 1;
}

int operand(void) {
    value_calls++;
    return 7;
}

int main(void) {
    int data[3] = {11, 5, 13};
    int result = data[index_of_target()] *= operand();
    if (index_calls != 1 || value_calls != 1) return 1;
    if (result != 35 || data[1] != 35) return 2;
    if (data[0] != 11 || data[2] != 13) return 3;
    return 0;
}
