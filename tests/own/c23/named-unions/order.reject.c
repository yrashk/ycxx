// N3220 6.2.7p1 and 6.7.3.4p1. The same translation unit requires matching order.
union Sample { int value; char label; };
union Sample { char label; int value; }; //! error:7
