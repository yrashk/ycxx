// PP-EXPECT: int start = 19; int mark = 23; int dot = 29; int ℘value_suffix;

#define ℘value 19
#define q\u0301 23
#define mid·dot 29

int start = \u2118value;
int mark = q́;
int dot = mid\u00B7dot;
int ℘value_suffix;
