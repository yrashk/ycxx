// [dcl.stc], [basic.link]. An extern declaration at namespace or block
// scope names the same TLS object as the namespace-scope definition.
extern thread_local int value;

int* from_block() {
  thread_local extern int value;
  return &value;
}

thread_local int value = 41;

int main() {
  int* address = from_block();
  return address != &value || ++*address != 42 || value != 42;
}
