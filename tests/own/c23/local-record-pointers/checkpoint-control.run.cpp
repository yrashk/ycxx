// [dcl.ptr] and [dcl.init]. An incomplete class suffices for a pointer object.
struct Waiting;
int queue(int amount) {
    const Waiting *pending;
    int saved = amount;
    return saved;
}
int main() { return queue(53) != 53; }
