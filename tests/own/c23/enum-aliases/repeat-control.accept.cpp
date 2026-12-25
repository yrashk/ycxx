// [dcl.enum] and [dcl.typedef]. The typedef chain denotes the original enumeration.
typedef enum { Closed, Open } State;
typedef State Mode;
typedef Mode State;
typedef State State;
typedef State Mode;
