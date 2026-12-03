// weak_hooks.cpp's client, which defines every name the library references weakly: the library
// sees only the default-visible ones.
extern "C" {
int hidden_hook_data = 1;
void hidden_hook() {}
int default_hook_data = 2;
void default_hook() {}
int hidden_hooks();
void* default_data();
void* default_function();
extern void* default_table[2];
}
int main() {
  if (hidden_hooks() != 0) return 1;
  if (default_data() != &default_hook_data || default_table[0] != &default_hook_data) return 2;
  const auto function = reinterpret_cast<void*>(&default_hook);
  if (default_function() != function || default_table[1] != function) return 3;
  return 0;
}
