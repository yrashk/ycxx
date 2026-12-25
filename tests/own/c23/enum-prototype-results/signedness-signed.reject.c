typedef enum { scan_unready = -4, scan_done = 1 } ScanState;
extern ScanState read_scan(void);
extern unsigned int read_scan(void);  //! error:21
