// N3096 6.7.2.3p1,8,11. The intervening tag declaration cannot permit a changed member type.
struct Sample;
struct Sample { int value; };
struct Sample;
struct Sample { long value; }; //! error:8
