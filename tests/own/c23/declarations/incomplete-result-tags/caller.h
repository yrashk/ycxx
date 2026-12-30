struct Block { int lane[2]; };

int main(void) {
    Packet input = {{13, -17}};
    struct Block result = summary(input, 23);
    if (input.lane[0] != 13 || input.lane[1] != -17) return 1;
    return result.lane[0] != 13 || result.lane[1] != 6;
}
