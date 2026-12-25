// N3096 6.9.2p2 and 6.7.10p11. Repeated tentative definitions still give one zero value.
extern char letter;
char letter;
char letter;
_Bool ready;
extern bool ready;
unsigned short width;
extern unsigned short int width;
signed long long balance;

int main(void) {
    if (letter != 0 || ready)
        return 1;
    if (width != 0 || balance != 0)
        return 2;
    return 0;
}
