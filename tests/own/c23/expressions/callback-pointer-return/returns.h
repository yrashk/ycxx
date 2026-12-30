typedef struct AllocationUnit {
    unsigned long header;
    const char *name;
    unsigned long data;
} AllocationUnit;

typedef void *(*Allocate)(void *, unsigned long, unsigned long);
struct AllocationState {
    int marker;
    Allocate const allocate;
    void *context;
};

void *record_direct_allocate(void *, unsigned long, unsigned long);

void *callback_unit(const struct AllocationState *state)
{
    return state->allocate(state->context, 1, sizeof(AllocationUnit));
}

void *callback_product(const struct AllocationState *state, int count, unsigned long width, unsigned long scale)
{
    return state->allocate(state->context, count, width * scale);
}

void *direct_product(const struct AllocationState *state, int count, unsigned long width, unsigned long scale)
{
    return record_direct_allocate(state->context, count, width * scale);
}
