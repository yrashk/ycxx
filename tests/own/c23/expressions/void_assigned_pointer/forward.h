#include "api.h"

void send(int index) {
    struct Parcel *item;
    item = fetch(index);
    release(item);
}

void preview(int index) {
    const struct Parcel *item;
    item = fetch(index);
    inspect(item);
}
