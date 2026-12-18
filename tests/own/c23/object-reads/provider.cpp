extern "C" {
int sample = 0;
int read_sample(void);
int has_sample(void);
}

int main() {
    if (read_sample() != 0 || has_sample() != 0)
        return 1;
    sample = -13;
    if (read_sample() != -13 || has_sample() != 1)
        return 2;
    sample = 42;
    if (read_sample() != 42)
        return 3;
    return 0;
}
