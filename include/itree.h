/* Defines structures used to implement incoming tree */
#ifndef __ITREE_H
#define __ITREE_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "address.h"
#include "itable.h"
#include "btree.h"
#include "save_update.h"


#define MAX_CHILDREN_NUM 100

/* Incoming tree node */
struct s_itnode{
  /* Source address space */
  address_set source;
  /* Array of children */
  int num_children;
  /* Number of currently allocated children entries */
  int limit;
  struct s_itnode* children[MAX_CHILDREN_NUM];
  /* Associated incoming interface */
  __u32 interface;
  /* Pointer to parent node */
  struct s_itnode* parent;
};

typedef struct s_itnode itnode;

/* Incoming tree */
struct s_itree{
  itnode* root;
  /* Corresponding binary address tree, used to quickly find addresses */
  struct s_btnode* address_tree;
  /* Current size in nodes */
  int nodes;
};

typedef struct s_itree itree;

/* Functions for incoming tree manipulation */
void initialize_itree();
char* print_itree();

#endif









