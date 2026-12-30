#include "api.h"

int via_alias(int input) {
    Reading current;
    current.value = input;
    return current.value;
}

int via_tag(int input) {
    struct Reading current;
    current.value = input;
    return current.value;
}

int scoped(int input) {
    Sample current;
    current.value = input;
    {
        Reading current;
        current.value = 41;
        if (current.value != 41) return 1;
    }
    return current.value;
}

void publish(int input) {
    Reading first;
    first.channel = 7;
    first.value = input;
    {
        Sample second;
        second.channel = 11;
        second.value = 29;
        inspect(&first, &second);
    }
}
