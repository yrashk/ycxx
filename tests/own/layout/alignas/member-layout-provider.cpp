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

extern "C" void fill(Envelope* value) {
  value->lead = 3;
  value->slots[0].tag = 5;
  value->slots[1].tag = 7;
  value->packed.lead = 6;
  value->packed.value = 8;
  value->tail = 9;
}

extern "C" int inspect(const Envelope* value) {
  auto base = reinterpret_cast<unsigned long>(value);
  auto first = reinterpret_cast<unsigned long>(&value->slots[0]);
  auto second = reinterpret_cast<unsigned long>(&value->slots[1]);
  auto packed = reinterpret_cast<unsigned long>(&value->packed.value);
  auto tail = reinterpret_cast<unsigned long>(&value->tail);
  if (base % 16 != 0) return 1;
  if (first - base != 16 || second - first != 16 || packed - base != 56 || tail - base != 64) return 2;
  if (value->lead != 3 || value->slots[0].tag != 5 || value->slots[1].tag != 7 || value->packed.lead != 6 ||
      value->packed.value != 8 || value->tail != 9)
    return 3;
  return 0;
}
