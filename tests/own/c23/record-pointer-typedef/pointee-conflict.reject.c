typedef struct ClockInput { int measure; } ClockInput;
typedef ClockInput * const Feed;
typedef const ClockInput * const Feed; //! error@+0:34
