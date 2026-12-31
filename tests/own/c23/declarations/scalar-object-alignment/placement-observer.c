// Independent AMD64 ELF observer. uintptr_t is available on this target.
#include <stdint.h>

extern int report;
extern int count;
extern int signal_strength;
extern char marker;
extern int neutral;
extern int ordinary;

int main(void)
{
    if ((uintptr_t)&report % 8 || report != 8351)
        return 1;
    if ((uintptr_t)&count % 16 || count != 0)
        return 2;
    if ((uintptr_t)&signal_strength % 32 || signal_strength != 6143)
        return 3;
    if ((uintptr_t)&marker % 8 || marker != 0)
        return 4;
    if ((uintptr_t)&neutral % _Alignof(int) || neutral != 27 || ordinary != 19)
        return 5;
    return 0;
}
