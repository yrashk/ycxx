// [dcl.enum], [conv.prom] and [basic.scope.block]. Test the completed enum and its promotion.
// EXIT: 0
enum Level : signed char { floor_level = -22, second };
static_assert(sizeof(second) == 1);
static_assert(sizeof(+second) == sizeof(int));
int level() { return second; }
int add_level(int second) { return second + floor_level; }
int main() {
    if (level() != -21) return 1;
    if (add_level(8) != -14) return 2;
    return 0;
}
