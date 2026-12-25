void record_discarded_parameters(const void *address, unsigned long count);
unsigned long downstream_value(unsigned long value);
int downstream_status(unsigned long value);

void discard_then_record(void *const context, void *payload, unsigned long count, unsigned long flags)
{
    (void)context, (void)payload, (void)flags;
    record_discarded_parameters(payload, count);
    (void)count;
    record_discarded_parameters(context, flags);
}

unsigned long discard_then_return(const void *context, unsigned long ignored, unsigned long result)
{
    (void)context, (void)ignored;
    return result;
}

unsigned long discard_then_forward_value(unsigned long value)
{
    (void)value;
    return downstream_value(value);
}

int discard_then_forward_status(unsigned long value)
{
    (void)value;
    return downstream_status(value);
}
