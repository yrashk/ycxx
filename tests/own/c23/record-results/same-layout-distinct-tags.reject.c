// Same member geometry does not make distinct tags compatible in one scope.
typedef struct North { int first; int second; } North;
typedef struct South { int first; int second; } South;
extern North select_direction(void);
extern South select_direction(void); //! error
