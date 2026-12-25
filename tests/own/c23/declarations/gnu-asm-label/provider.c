int through_probe(int value);

int wire_step(int value)
{
    return value + through_probe(7);
}

int wire_probe(int value)
{
    return value * 5;
}

int public_step(int value)
{
    return value + 6;
}

int public_probe(int value)
{
    return value + 4;
}
