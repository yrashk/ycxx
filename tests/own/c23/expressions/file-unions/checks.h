#ifdef __cplusplus
extern "C" {
#endif
extern union Count cleared;
extern union Count signed_count;
extern union Count selected;
extern union Count revised;
extern union Byte compact;
#ifdef __cplusplus
}
#endif

int main(void)
{
    if (cleared.value != 0 || signed_count.value != -37) return 1;
    if (selected.value != 19 || revised.value != 29) return 2;
    if (compact.code != (unsigned char)-2) return 3;
    if (sizeof compact != sizeof(int) || alignof(union Byte) != alignof(int)) return 4;
    if ((void *)&compact != (void *)&compact.code) return 5;
    selected.value = 41;
    return revised.value != 29 || selected.value != 41;
}
