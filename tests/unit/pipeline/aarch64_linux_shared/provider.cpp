// A shared object's interface (#1991, #2022): default-visible definitions, which another module
// may interpose and which its own code reaches through the PLT and GOT, hidden ones, which it
// reaches directly, data the executable reads and writes, addresses in its data, and a call back
// into the executable.
int counter = 5;
[[gnu::visibility("hidden")]] int hidden_which() { return 1; }
int which() { return 1; }
int api() { return which(); }
int api_hidden() { return hidden_which(); }
void bump() { ++counter; }
int read_counter() { return counter; }
int (*pointer)() = &which;
static int local_value = 7;
int* local_pointer = &local_value;
int via_pointer() { return pointer() * 10 + *local_pointer; }
int host_value();
int call_host() { return host_value() + 1; }
[[gnu::visibility("hidden")]] int hidden_data = 3;
int read_hidden() { return hidden_data; }
