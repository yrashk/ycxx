#include "api.h"

int compare_locals(Compare cmp, int a, int b) {
    int left = a;
    const int right = b;
    return cmp(&left, &right);
}

int compare_pointers(Compare cmp, int *a, const int *b) {
    return cmp(a, b);
}

int compare_null(Compare cmp, const int *b) {
    return cmp(0, b);
}

int change_local(Change change, int initial) {
    int value = initial;
    int saved = change(&value);
    return value - saved;
}
