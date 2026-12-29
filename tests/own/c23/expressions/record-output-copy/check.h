int main(void) {
    struct Packet queue[3] = {{31, 4}, {45, -9}, {58, 6}};
    struct Packet *out = &queue[1];
    if (take(out, queue, 1) != 2 || out->sequence != 45 || out->weight != -9) return 1;
    if (take(out, queue, 2) != 3 || out->sequence != 58 || out->weight != 6) return 2;
    if (reset(out) != 7 || out->sequence != -1 || out->weight != 0) return 3;
    if (queue[0].sequence != 31 || queue[0].weight != 4) return 4;
    if (queue[2].sequence != 58 || queue[2].weight != 6) return 5;
    return 0;
}
