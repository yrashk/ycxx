// Assembled by GCC: a GOT access of the second element of the executable's table, a GOT
// relocation with a nonzero addend, which the link relaxes to the element's own address.
  .text
  .globl second
  .type second, %function
second:
  adrp x0, :got:table+8
  ldr x0, [x0, :got_lo12:table+8]
  ret
  .size second, .-second
