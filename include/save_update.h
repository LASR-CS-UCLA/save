/* Defines structure for SAVE update */
#ifndef __SAVE_UPDATE_H
#define __SAVE_UPDATE_H

#include "address.h"

/* Priority structure */
struct s_prio {
  int length;
  unsigned char* entries;
};
 
typedef struct s_prio prio;

/* SAVE update */
struct ssu {
  unsigned char SAVE_version;  
  int seqnum;
  prefix destination;
  ASV asv;
  unsigned char appendable;
  prio priority;
  __u32 interface;
};

typedef struct ssu SAVE_update;

#endif













