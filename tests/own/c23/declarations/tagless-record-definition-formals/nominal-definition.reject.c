// N3096 6.2.7p1 and 6.7.6.3p14. Layout coincidence does not give same-TU identity.
typedef struct { int horizontal; } FirstReading;
typedef struct { int horizontal; } SecondReading;
typedef SecondReading ConflictingReading;

int await_reading(const FirstReading *pending);
int await_reading(const ConflictingReading *const pending)  //! error@+0:5
{
    return pending == nullptr;
}
