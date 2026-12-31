#ifdef __cplusplus
extern "C" {
#endif
extern Gauge narrowed;
extern union Gauge restored;
extern union Scale widened;
extern Pair first;
extern union Pair second;
extern Pair revised;
#ifdef __cplusplus
}
#endif

int main(void)
{
    if (narrowed.byte != (unsigned char)-3 || restored.full != 2053) return 1;
    if (widened.large != 4099 || revised.right != 71) return 2;
    if (first.left != 61 || second.right != 61) return 3;
    if ((void *)&narrowed.byte != (void *)&narrowed) return 4;
    second.right = 79;
    if (first.left != 61 || revised.right != 71) return 5;
    return second.right != 79;
}
