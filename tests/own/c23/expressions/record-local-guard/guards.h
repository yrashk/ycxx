struct GuardRecord {
    int value;
};

typedef void *(*ProvideGuardRecord)(int);
struct GuardProvider {
    ProvideGuardRecord provide;
};

void *provide_guard_record(int);

int stored_negated(int code)
{
    const struct GuardRecord *selected;
    selected = (const struct GuardRecord *)provide_guard_record(code);
    if (!selected)
        return -17;
    return 29;
}

int stored_null_left(const struct GuardProvider *provider, int code)
{
    struct GuardRecord *selected;
    selected = (struct GuardRecord *)provider->provide(code);
    if (0x0UL == selected)
        return 31;
    return -43;
}

int stored_null_right(int code)
{
    struct GuardRecord *selected;
    selected = (struct GuardRecord *)provide_guard_record(code);
    if (selected != nullptr)
        return 47;
    return -59;
}

int incoming_guard(const struct GuardRecord *selected)
{
    if (!selected)
        return -61;
    return 67;
}
