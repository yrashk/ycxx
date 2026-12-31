struct Strip { char lead; int value; char end; };
typedef struct Strip Band;
union Overlay { char label[13]; long long serial; };
typedef union Overlay Data;

unsigned long strip_alignment(void);
unsigned long band_alignment(void);
unsigned long overlay_alignment(void);
unsigned long data_alignment(void);
