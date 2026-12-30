int main(void) {
    struct Box box = {2, {{10, -1}, {11, -2}, {12, -3}}, 68};
    struct Pair result = {-1, -1};
    if (put(&box, 2) != 3) return 1;
    if (get(&box, &result, 1) != 2 || result.key != -13 || result.delta != 47) return 2;
    if (get(&box, &box.slots[1], 1) != 2) return 3;
    if (box.slots[0].key != 10 || box.slots[0].delta != -1) return 4;
    if (stage(&box, &result) || result.key || result.delta) return 5;
    if (box.slots[0].key != 12 || box.slots[0].delta != -3) return 6;
    if (box.slots[1].key != -13 || box.slots[1].delta != 47) return 7;
    if (box.slots[2].key != 12 || box.slots[2].delta != -3) return 8;
    return box.offset != 2 || box.guard != 68;
}
