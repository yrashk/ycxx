// EXIT: 42
// N3220 4p6, 6.7.7.4p14 and 6.10.5. The GNU suffix precedes a plain declaration and definition.
#define VALUE_CONTRACT __attribute__((__nothrow__, __const__()))
int twice(int input) VALUE_CONTRACT;
int twice(int);
int twice(int input) { return input + input; }

int main(void) { return twice(21); }
