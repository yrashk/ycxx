// N3220 6.7.3.3p3,12. The successor of one is outside the range of bool.
enum Switch : bool {
    on = 1,
    next //! error:5
};
