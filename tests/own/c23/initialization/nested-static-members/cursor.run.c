// N3096 6.7.10p18–22, N3220 6.7.11p18–22 and 6.6p9,11.
// PEER: observer.cpp
// EXIT: 0
struct Slot {
    unsigned int key;
    int *target;
    int bias;
};

struct Shelf {
    int prefix;
    struct Slot slots[3];
    int suffix;
};

int left = 31;
int right = 47;
enum { middle_slot = 1 };

// Resume at the pointer, cross the element boundary, then leave the array.
struct Shelf crossing = {
    .slots[2 - 1].key = -1, &left, -5,
    16, &right, 17,
    18
};

// Each brace pair sets its own current object. The outer 29 skips slot 2.
struct Shelf bounded = {
    20,
    { [0].bias = 21, { .target = &right, 22 } },
    29
};

// A partial override preserves the other fields. Replacing a whole
// element clears even the address that its earlier initializer supplied.
struct Shelf changed = {
    .slots = { { 41, &left, 42 }, { 43, &right, 44 }, { 45, &left, 46 } },
    .slots[0].key = 51,
    .slots[2].target = &right,
    .slots[middle_slot] = { .bias = 54 },
    .slots[0].key = 61
};

struct Shelf replaced = {
    .slots[2].target = &left,
    .slots = { [1] = { 70, &right, 71 } },
    72
};

struct Shelf cleared = {
    .slots[0] = { 80, &left, 81 },
    .slots[0] = {},
    { 82, &right, 83 }
};

struct Shelf blank = {};

int observe(void);

int main(void) {
    return observe();
}
