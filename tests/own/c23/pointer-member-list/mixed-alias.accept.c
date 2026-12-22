typedef unsigned short Grade;

struct Conveyor {
    unsigned char signal;
    const volatile Grade cutoff, *const inbound, *volatile outbound, seal;
    unsigned char final_code;
};
