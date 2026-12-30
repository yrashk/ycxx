// N3096 6.2.7 and 6.7.6.3. Equal ranges do not identify distinct enumeration types.
typedef enum { cold = -7, hot = 3 } Temperature;
typedef enum { slow = -7, fast = 3 } Speed;
Temperature sample(void);
Speed sample(void) { return fast; } //! error:7
