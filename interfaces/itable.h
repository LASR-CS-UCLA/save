#ifndef __ITABLE_H
#define __ITABLE_H

#include "address.h"

struct s_itentry{
  prefix SAS;
  __u32 iif;
};

typedef struct s_itentry itentry;

#define MAX_ITABLE_LENGTH 100;

struct s_itable{
  int length;
  itentry* entries;
};

typedef struct s_itable itable;

void insert(char* address, int mask, char* interface);

void remove(char* address, int mask); 

#endif
