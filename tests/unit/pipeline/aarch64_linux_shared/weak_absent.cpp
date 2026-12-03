// weak_hooks.cpp's client, which defines none of the names the library references weakly.
extern "C" {
int hidden_hooks();
void* default_data();
void* default_function();
extern void* default_table[2];
}
int main() {
  if (hidden_hooks() != 0) return 1;
  return !default_data() && !default_function() && !default_table[0] && !default_table[1] ? 0 : 2;
}
