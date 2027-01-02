// N3096 6.5.16.1. Read the copied value in another function after the source changes.
struct Pair { int low; int high; };
struct Pair published;
void save(void)
{
    struct Pair local = { -71, 89 };
    published = local;
    local.high = 5;
}
int observe(void) { return published.high; }
int main(void)
{
    save();
    if (published.low != -71) return 1;
    return observe() != 89;
}
