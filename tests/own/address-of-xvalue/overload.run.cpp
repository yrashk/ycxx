// [over.match.oper]. A user-defined unary operator can accept an xvalue.
// EXIT: 0
struct Box {};
int operator&(Box&&) { return 17; }
int main() {
    Box box;
    return &static_cast<Box&&>(box) != 17;
}
