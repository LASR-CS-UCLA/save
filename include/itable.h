/* Defines structures used to implement incoming table */
#ifndef __ITABLE_H
#define __ITABLE_H

#include "address.h"

#define MAX_ITABLE_LENGTH 100

/* Incoming table entry */
struct s_itentry{
  prefix source;
  __u32 interface;
};

typedef struct s_itentry itentry;

/* Incoming table */
struct s_itable{
  int length;
  /* Current allocated num entries */
  int limit;
  itentry* entries;
};

typedef struct s_itable itable;

/* Some functions for incoming table manipulation */ 
void initialize_itable();
void insert_ientry(prefix SAS, __u32 interface);
void remove_ientry(prefix SAS);
char* print_itable();

#endif





