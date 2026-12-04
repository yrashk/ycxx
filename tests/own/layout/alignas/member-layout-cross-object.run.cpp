// [dcl.align], [basic.align]: a class with an aligned member class of a class template and an
// aligned pack member, laid out alike by both objects (#303).
// PEER: member-layout-provider.cpp
// EXIT: 0
template <class T> struct Slots {
  struct alignas(T) Slot { char tag; };
};
template <class... T> struct Packed {
  char lead;
  alignas(T...) char value;
};
struct alignas(16) Sixteen { char c; };

struct Envelope {
  char lead;
  Slots<Sixteen>::Slot slots[2];
  Packed<short, long> packed;
  char tail;
};

extern "C" int inspect(const Envelope* value);
extern "C" void fill(Envelope* value);
Envelope global;

int main() {
  Envelope automatic;
  fill(&global);
  fill(&automatic);
  if (int error = inspect(&global)) return error;
  if (int error = inspect(&automatic)) return 10 + error;
  if (sizeof(Envelope) != 80 || alignof(Envelope) != 16) return 20;
  if (reinterpret_cast<unsigned long>(&automatic.tail) - reinterpret_cast<unsigned long>(&automatic) != 64) return 21;
  return automatic.slots[1].tag == 7 && automatic.packed.value == 8 ? 0 : 22;
}
