/* An archive member that only the reference in group-b-ghost.o's losing group demands.
   GNU ld and LLD load it, so its second from_a is a duplicate. */
.data
.globl ghost
.type ghost,@object
ghost:
    .long 1
.size ghost, .-ghost

.text
.globl from_a
.type from_a,@function
from_a:
    ret
.size from_a, .-from_a
.section .note.GNU-stack,"",@progbits
