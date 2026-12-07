// PARITY: #3142. AArch64 runtime stack allocation is tracked there.
// REQUIRES: linux-x86_64
constexpr void* value = __builtin_alloca(1);  //! error
