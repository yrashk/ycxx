// N3096 6.7.10p3. The previous declaration fixes the last available slot.
extern unsigned int counts[2];
unsigned int counts[] = {1, 2, 3}; //! error:32
