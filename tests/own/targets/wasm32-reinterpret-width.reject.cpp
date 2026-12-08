// #2549, [expr.reinterpret.cast]/4-5 on ILP32 wasm32: pointers convert to 32-bit and wider
// integers, while narrower integers (short, char, bool) are still rejected.
// FLAGS: --target=wasm32-unknown-unknown
// XFAIL: gcc GCC selects its target without --target

int ok_i32(void* p) { return reinterpret_cast<int>(p); }
long long ok_i64(void* p) { return reinterpret_cast<long long>(p); }
unsigned long long ok_u64(void* p) { return reinterpret_cast<unsigned long long>(p); }
void* ok_from_i64(long long v) { return reinterpret_cast<void*>(v); }

short narrow_short(void* p) { return reinterpret_cast<short>(p); } //! error
unsigned short narrow_ushort(void* p) { return reinterpret_cast<unsigned short>(p); } //! error
char narrow_char(void* p) { return reinterpret_cast<char>(p); } //! error
bool narrow_bool(void* p) { return reinterpret_cast<bool>(p); } //! error
