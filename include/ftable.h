#ifndef __FTABLE_H
#define __FTABLE_H

#include "address.h"

/* SAVE broadcast period in seconds */
#define BROADCAST_PERIOD 30
/* Threshold in seconds before next broadcast,
   below which passing update can be
   appended with our SAS */
#define BROADCAST_THRESHOLD 5

/* Initial length of forwarding table */
#define MAX_FTABLE_LENGTH 100

/* Entry states, just for compatibility with previous 
   definition of SAVE, since timestamp is used instead */
enum state{TODO, DONE};

/* Forwarding table entry */
struct s_ftentry{
  prefix destination;
  __u32 nexthop;
  enum state entry_state;
  unsigned long timestamp;
  int seqnum;
};

typedef struct s_ftentry ftentry;

/* Forwarding table */
struct s_ftable{
  int length;
  /* Current allocated num entries*/
  int limit;
  ftentry* entries;
};

typedef struct s_ftable ftable;
 
/* Some functions for table manipulation */ 
void initialize_ftable();
void insert_fentry(char* address, int mask, char* nexthop);
void remove_fentry(char* address, int mask);
char* print_ftable();
void process_ft_update(char* update);
int find_in_ftable(prefix address);

#endif






