// PEER: owner.cpp
// N3096 §6.2.2p2–4. The extern declaration keeps the prior internal linkage.
static int balance = 17;
extern int balance;

int *external_balance(void);

int main(void) {
    int *other = external_balance();
    if (other == &balance) return 1;
    if (*other != 41 || balance != 17) return 2;
    balance = 5;
    if (*other != 41) return 3;
    *other = 23;
    if (balance != 5 || *external_balance() != 23) return 4;
    return 0;
}
