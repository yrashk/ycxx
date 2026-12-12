// [expr.new], [expr.delete]. The expression chooses the alignment-aware
// overloads for a type whose alignment exceeds the default allocation alignment.
struct alignas(64) Payload { char value; };

int main() {
  Payload* object = new Payload{'x'};
  const bool ok = reinterpret_cast<unsigned long>(object) % 64 == 0 && object->value == 'x';
  delete object;
  return ok ? 0 : 1;
}
