/* This file defines some structures that are needed for 
   address manipulation. Addresses are always in host order*/

#ifndef __ADDRESS_H
#define __ADDRESS_H

#include <linux/types.h>
#include <stdio.h>

/* Address/mask */
struct s_prefix{
  __u32  address; 
  char mask;
};

typedef struct s_prefix prefix;

/* Set of prefixes, effectively an address space */
struct s_address_set{
  int length;
  int limit;
  prefix* set;
};

typedef struct s_address_set address_set;

/* Address space vector */
struct s_ASV {
  int length;
  int limit;
  address_set* vector;
};

typedef struct s_ASV ASV;

/* Some functions to manipulate the above structures */
void print_prefix(FILE* file, struct s_prefix* p);
void print_address_set(FILE* file, struct s_address_set* as);
void print_ASV(FILE* file, struct s_ASV* asv);
void copy_address_set(struct s_address_set* a1, struct s_address_set* a2);
void copy_ASV(struct s_ASV* a1, struct s_ASV* a2);
prefix shrink_set(address_set* as);
__u32 get_random_address(prefix p);

#endif






