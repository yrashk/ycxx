#ifdef __cplusplus
extern "C" {
#endif
extern struct Entry *active;
#ifdef __cplusplus
}
#endif
static struct Entry fallback = {11, 13};
struct Entry *external = &fallback;

int main(void)
{
    struct Entry *saved = active;
    if (!saved || saved->key != 3 || retained() != 7) return 1;
    if (store_value(17) != 17 || saved->value != 17 || retained() != 17) return 2;
    if (store_key(19) != 19 || fallback.key != 19 || fallback.value != 13) return 3;
    active = &fallback;
    external = saved;
    if (store_value(-23) != -23 || fallback.value != -23 || fallback.key != 19) return 4;
    if (store_key(29) != 29 || saved->key != 29 || saved->value != 17) return 5;
    active = saved;
    if (retained() != 17 || store_value(31) != 31) return 6;
    return saved->key != 29 || saved->value != 31 || fallback.value != -23;
}
