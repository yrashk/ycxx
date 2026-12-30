// N3096 6.2.7 and 6.7.6.3. A later prototype cannot change the defined result type.
typedef enum { shut = 0, open = 1 } Gate;
typedef enum { dark = 0, lit = 1 } Lamp;
Gate read_gate(void) { return shut; }
Lamp read_gate(void); //! error:6
