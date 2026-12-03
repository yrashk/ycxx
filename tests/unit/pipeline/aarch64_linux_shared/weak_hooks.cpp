// Built by GCC, whose declarations carry weak and visibility attributes: names the library
// references weakly and nothing in it defines. A hidden one is null whatever the executable
// defines; a default-visible one binds to the executable's definition, when it has one.
extern "C" {
[[gnu::weak, gnu::visibility("hidden")]] extern int hidden_hook_data;
[[gnu::weak, gnu::visibility("hidden")]] void hidden_hook();
[[gnu::weak]] extern int default_hook_data;
[[gnu::weak]] void default_hook();
void* hidden_table[2] = {&hidden_hook_data, (void*)&hidden_hook};
void* default_table[2] = {&default_hook_data, (void*)&default_hook};
// Bit 0: the code sees a hidden name's address as nonzero; bit 1: the data does.
int hidden_hooks() {
  return (&hidden_hook_data != nullptr || &hidden_hook != nullptr) | (hidden_table[0] || hidden_table[1]) << 1;
}
void* default_data() { return &default_hook_data; }
void* default_function() { return (void*)&default_hook; }
}
