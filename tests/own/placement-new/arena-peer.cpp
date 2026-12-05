// Defines placement allocation functions that the test's new-expressions call, and calls the
// one the test defines, so both sides of the call ABI and the names
// `_ZnwmiRK5Arena`, `_ZnamP5Arenal` and `_ZnwmR5Arenac` meet ([expr.new], [basic.stc.dynamic]).
using Size = decltype(sizeof(0));
struct Arena {
  alignas(16) unsigned char storage[256];
  Size used;
  int requests;
  int last_tag;
};

void* operator new(Size bytes, int tag, const Arena& arena) {
  Arena& a = const_cast<Arena&>(arena);
  ++a.requests;
  a.last_tag = tag;
  void* p = a.storage + a.used;
  a.used += (bytes + 15) / 16 * 16;
  return p;
}

// A non-throwing placement function that refuses a negative tag by returning null.
void* operator new[](Size bytes, Arena* a, long tag) noexcept {
  ++a->requests;
  a->last_tag = int(tag);
  if (tag < 0) return nullptr;
  void* p = a->storage + a->used;
  for (Size i = 0; i < bytes; ++i) a->storage[a->used + i] = 0xa5;
  a->used += (bytes + 15) / 16 * 16;
  return p;
}

void* operator new(Size bytes, Arena& a, char mark) noexcept;  // the test defines it

extern "C" short* peer_places(Arena& a) { return new (a, 'p') short(12); }
