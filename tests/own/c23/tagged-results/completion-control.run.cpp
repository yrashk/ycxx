// [dcl.type.elab] and [dcl.fct]. Completing Page leaves the function type unchanged.
struct Page;
const struct Page *current();
struct Page { int number; };
struct Page const *current();
Page first{17};
const Page *current() { return &first; }
int main() { return current() != &first; }
