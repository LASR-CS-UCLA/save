/* Contains structures for network interface table */
#ifndef __INTERFACE_H
#define __INTERFACE_H

#define MAX_INTTABLE_LENGTH 100

/* Interface table entry */
struct s_intentry{
  unsigned char hwaddress[20];
  int hwaddr_len;
  __u32 ipaddress;
  char name[10];
};

typedef struct s_intentry intentry;

/* Interface table */
struct s_inttable{
  int length;
  /* Current allocated num entries*/
  int limit;
  intentry* entries;
};

typedef struct s_inttable inttable;

#endif


