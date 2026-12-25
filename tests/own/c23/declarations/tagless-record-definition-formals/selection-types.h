#ifndef YCXX_C23_SELECTION_TYPES_H
#define YCXX_C23_SELECTION_TYPES_H

typedef struct { int sequence; } LedgerCell;
typedef LedgerCell IntermediateCell;
typedef IntermediateCell ChosenCell;
typedef const LedgerCell *CellPointer;

int select_missing(const LedgerCell *, CellPointer);
int reverse_selection(CellPointer, const LedgerCell *);
int observe_selection(const LedgerCell *, const LedgerCell *);

#endif
