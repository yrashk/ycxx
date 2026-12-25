// N3096 6.5.2.1, 6.5.16.1 and 6.7.10p22. Write both explicit and omitted elements.
int samples[4] = {-7, +9,};
unsigned int counts[2] = {3, -1};

static void update(int index) {
    samples[index] = -11;
    counts[1] = 4;
}

int main(void) {
    if (samples[0] != -7 || samples[1] != 9 || samples[2] || samples[3]) return 1;
    if (counts[0] != 3 || counts[1] != 4294967295U) return 2;
    update(3);
    if (samples[3] != -11 || counts[1] != 4) return 3;
    return samples[2] != 0 || counts[0] != 3;
}
