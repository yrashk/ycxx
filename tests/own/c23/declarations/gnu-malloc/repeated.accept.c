// N3096 6.7p4 and 6.7.6.3. Adding a GNU attribute preserves the pointer result type.
extern unsigned char *reserve_block(unsigned long);
extern unsigned char *reserve_block(unsigned long size) __attribute__((malloc));
extern unsigned char *reserve_block(unsigned long) __attribute__((__malloc__));
extern unsigned char *reserve_block(unsigned long);
