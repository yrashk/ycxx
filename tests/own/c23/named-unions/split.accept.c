// N3220 6.2.3p1 and 6.7.3.2p16-19. The tag and ordinary alias can share a spelling.
union Storage { unsigned char bytes[9]; long word; };
typedef union Storage Storage;
