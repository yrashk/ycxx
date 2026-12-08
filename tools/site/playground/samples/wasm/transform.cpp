// ycxx.org/try: compile C++26 to WebAssembly (wasm32 or wasm64), send a file from the VM into
// the browser's WebAssembly engine, and write the computed report back into the VM.
//   ycxx cxx --target=wasm32-unknown-unknown -nostdlib -Wl,--no-entry -Wl,--export-dynamic \
//     wasm/transform.cpp -o ~/browser/transform.wasm
//   wasm-run ~/browser/transform.wasm fib 20
//   wasm-run --in ~/samples/hello.cpp --out ~/browser/report.txt ~/browser/transform.wasm
//   cat ~/browser/report.txt
// expect-wasm-target: wasm32-unknown-unknown wasm64-unknown-unknown
// expect-wasm-invoke: fib(20) == 6765
// try-targets: wasm32-unknown-unknown wasm64-unknown-unknown
// try-flags: -nostdlib -Wl,--no-entry -Wl,--export-dynamic
// try-actions: run compile syntax
// try-run: browser-invoke fib 20

using u8 = unsigned char;
using u32 = unsigned int;

namespace {

constexpr int BUF_CAP = 65536;
u8 in_buf[BUF_CAP];
u8 out_buf[BUF_CAP];

constexpr int fib_impl(int n) {
  int a = 0;
  int b = 1;
  for (int i = 0; i < n; ++i) {
    int next = a + b;
    a = b;
    b = next;
  }
  return a;
}

static_assert(fib_impl(10) == 55);
static_assert(fib_impl(20) == 6765);

struct Writer {
  int pos = 0;

  void ch(char c) {
    if (pos < BUF_CAP) out_buf[pos++] = static_cast<u8>(c);
  }

  void str(const char* s) {
    for (; *s; ++s) ch(*s);
  }

  void dec(u32 v) {
    char tmp[16];
    int n = 0;
    do {
      tmp[n++] = static_cast<char>('0' + (v % 10u));
      v /= 10u;
    } while (v != 0u);
    while (n > 0) ch(tmp[--n]);
  }

  void hex8(u32 v) {
    constexpr char DIGITS[] = "0123456789abcdef";
    for (int shift = 28; shift >= 0; shift -= 4) {
      ch(DIGITS[(v >> shift) & 0xFu]);
    }
  }
};

bool is_space(u8 c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

}  // namespace

extern "C" u8* input_ptr() { return in_buf; }
extern "C" int input_cap() { return BUF_CAP; }
extern "C" u8* output_ptr() { return out_buf; }

extern "C" int fib(int n) {
  return n < 0 ? 0 : fib_impl(n);
}

extern "C" u32 fnv1a(int len) {
  if (len < 0) len = 0;
  if (len > BUF_CAP) len = BUF_CAP;
  u32 h = 2166136261u;
  for (int i = 0; i < len; ++i) {
    h ^= in_buf[i];
    h *= 16777619u;
  }
  return h;
}

extern "C" int process(int len) {
  if (len < 0) len = 0;
  if (len > BUF_CAP) len = BUF_CAP;

  u32 lines = 0;
  u32 words = 0;
  u32 ascii_letters = 0;
  bool in_word = false;
  for (int i = 0; i < len; ++i) {
    const u8 c = in_buf[i];
    if (c == '\n') ++lines;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) ++ascii_letters;
    if (is_space(c)) {
      in_word = false;
    } else if (!in_word) {
      in_word = true;
      ++words;
    }
  }
  if (len > 0 && in_buf[len - 1] != '\n') ++lines;

  Writer w;
  w.str("Computed in the browser's WebAssembly engine (compiled by ycxx)\n");
  w.str("bytes:   ");
  w.dec(static_cast<u32>(len));
  w.ch('\n');
  w.str("lines:   ");
  w.dec(lines);
  w.ch('\n');
  w.str("words:   ");
  w.dec(words);
  w.ch('\n');
  w.str("letters: ");
  w.dec(ascii_letters);
  w.ch('\n');
  w.str("fnv1a:   0x");
  w.hex8(fnv1a(len));
  w.ch('\n');
  w.str("preview: ");
  const int preview = len < 64 ? len : 64;
  for (int i = 0; i < preview; ++i) {
    u8 c = in_buf[i];
    if (c >= 'a' && c <= 'z') c = static_cast<u8>(c - 'a' + 'A');
    else if (c < 32 || c >= 127) c = ' ';
    w.ch(static_cast<char>(c));
  }
  w.ch('\n');
  return w.pos;
}
