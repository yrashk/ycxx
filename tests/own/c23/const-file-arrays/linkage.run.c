// PEER: provider.cpp
// N3096 6.2.2 and 6.9.2. A later extern retains the internal array's linkage.
static const int samples[2] = {3, 4};
extern const int samples[];
int provider_value(void);

int main(void) {
    if (samples[0] != 3 || samples[1] != 4) return 1;
    return provider_value() != 17;
}
