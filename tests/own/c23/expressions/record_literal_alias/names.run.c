// N3096 6.2.1 and 6.2.3. The parameter hides the typedef but leaves the tag visible.
// EXIT: 41
struct Token { int code; };
typedef struct Token Token;

int select_code(int Token) {
    return (struct Token){Token}.code;
}

int main(void) {
    return select_code(41);
}
