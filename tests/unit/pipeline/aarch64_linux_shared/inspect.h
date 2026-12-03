// How a function forms the first address it starts with ADRP (Arm ARM C6.2.10): 0 when the next
// instruction based on that register adds the page offset or accesses the variable itself (a
// direct address), 1 when it loads a 64-bit word from there (a GOT slot), 2 when its first 64
// instructions have no such pair.
inline int first_address_form(const void* function) {
  const unsigned* code = static_cast<const unsigned*>(function);
  for (int i = 0; i < 64; ++i) {
    if ((code[i] & 0x9f000000u) != 0x90000000u) continue;
    const unsigned reg = code[i] & 0x1fu;
    for (int j = i + 1; j < 64; ++j) {
      const unsigned insn = code[j];
      if (((insn >> 5) & 0x1fu) != reg) continue;
      if ((insn & 0xffc00000u) == 0xf9400000u) return 1;  // LDR (immediate, unsigned offset), 64-bit
      if ((insn & 0xffc00000u) == 0x91000000u) return 0;  // ADD (immediate), 64-bit
      if ((insn & 0x3b000000u) == 0x39000000u) return 0;  // a narrower load or store of the variable
    }
    return 2;
  }
  return 2;
}
