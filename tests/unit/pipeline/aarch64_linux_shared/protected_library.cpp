// Built by GCC: protected data, which the library's own code reads directly, so no copy in an
// executable can stand for it.
[[gnu::visibility("protected")]] int protected_value = 5;
int read_protected() { return protected_value; }
