// [dcl.enum] An opaque enum with a fixed underlying type is complete.
// EXIT: 0
enum Key : unsigned int;
Key preserve(Key key) { return key; }
enum Key : unsigned int { High = 4294967295U };
int main() { return preserve(High) != High; }
