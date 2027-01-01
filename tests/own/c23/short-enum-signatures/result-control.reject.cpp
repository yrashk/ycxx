// [over.load]. A return type change alone cannot introduce an overload.
enum Delta : short { Debt = -213 };
Delta measure(int);
short measure(int); //! error
