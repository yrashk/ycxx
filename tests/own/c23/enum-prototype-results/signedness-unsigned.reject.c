typedef enum { scan_ready = 4, scan_done = 12 } ScanState;
extern int read_scan(void);
extern ScanState read_scan(void);  //! error:18
