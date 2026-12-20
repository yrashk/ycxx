// [dcl.link]. Export an independent object with the same name.
extern "C" {
int samples[2] = {8, 17};

int provider_value() {
    return samples[1];
}
}
