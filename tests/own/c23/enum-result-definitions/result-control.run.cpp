// [dcl.enum] and [stmt.return]. Keep a single nominal result type throughout.
// EXIT: 0
enum Mode : int { Idle = 13, Active = 17 };
enum Mode echo(enum Mode);
enum Mode echo(enum Mode value) { return value; }
int main() { return echo(Active) != 17; }
