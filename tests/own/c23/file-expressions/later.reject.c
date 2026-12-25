// N3096 6.6 and 6.7.10. The operand of sizeof must already be declared.
int values[] = {1, sizeof later}; //! error:27
int later;
