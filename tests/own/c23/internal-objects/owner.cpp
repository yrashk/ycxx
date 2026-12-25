// [dcl.link] Give both exported names C language linkage.
extern "C" {
int balance = 41;

int *external_balance() {
    return &balance;
}
}
