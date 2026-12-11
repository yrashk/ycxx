/* Clean-room POSIX <dirent.h> (#3680). */
#ifndef __YCXX_CROSS_DIRENT_H
#define __YCXX_CROSS_DIRENT_H

#include <sys/types.h>
#include <ycxx_abi/target_abi.h>

typedef struct __ycxx_DIR DIR;

struct dirent {
  ino_t d_ino;
#if defined(__APPLE__)
  unsigned long long d_seekoff;
  unsigned short d_reclen;
  unsigned short d_namlen;
  unsigned char d_type;
  char d_name[1024];
#else
  off_t d_off;
  unsigned short d_reclen;
  unsigned char d_type;
  char d_name[256];
#endif
};

#define DT_UNKNOWN 0
#define DT_FIFO 1
#define DT_CHR 2
#define DT_DIR 4
#define DT_BLK 6
#define DT_REG 8
#define DT_LNK 10
#define DT_SOCK 12

__YCXX_EXTERN_C_BEGIN

DIR* opendir(const char*);
DIR* fdopendir(int);
struct dirent* readdir(DIR*);
int closedir(DIR*);
void rewinddir(DIR*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_DIRENT_H */
