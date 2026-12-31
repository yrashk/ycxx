int probe(const struct Packet *src, int seed)
{
    struct Packet direct = *src;
    struct Packet local = direct;
    struct Packet empty = {};
    struct Packet first = {seed};
    struct Packet last = {.count = seed};
    struct Packet both = {seed, 31};
    direct.id = 41;
    if (direct.id != 41 || direct.count != 23) return 1;
    if (local.id != 71 || local.count != 23) return 2;
    if (empty.id != 0 || empty.count != 0) return 3;
    if (first.id != seed || first.count != 0) return 4;
    if (last.id != 0 || last.count != seed) return 5;
    if (both.id != seed || both.count != 31) return 6;
    return 0;
}

int main(void)
{
    struct Packet original = {71, 23};
    int result = probe(&original, -17);
    if (result) return result;
    if (original.id != 71 || original.count != 23) return 7;
    return probe(&original, 53);
}
