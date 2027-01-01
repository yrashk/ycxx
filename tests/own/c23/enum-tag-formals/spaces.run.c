// N3096 6.2.3 and 6.7.2.3. The tag and the ordinary identifier denote different types.
// EXIT: 0
typedef int Level;
enum Level { Down = -3, Up = 7 };
int read_level(enum Level Level) { return Level; }
int main(void) { return read_level(Down) != -3; }
