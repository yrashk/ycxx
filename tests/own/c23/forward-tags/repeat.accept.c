// N3096 6.7.2.3p1,4,11. The intervening tag declaration preserves the same type.
struct Sample;
struct Sample { int value; };
struct Sample;
struct Sample { int value; };
