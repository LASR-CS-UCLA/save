/* Implements binary tree ordered on address 
   and mask of a prefix */
#ifndef __BTREE_H
#define __BTREE_H

#include "itree.h"
#include "address.h"

/* Binary tree node */
struct s_btnode{
  prefix IPA;
  struct s_btnode* left;
  struct s_btnode* right;
  /* Pointer to node containing this address
     in incoming tree */
  struct s_itnode* inc_node;
};

typedef struct s_btnode btnode;

/* Some functions for btree manipulation */
void print_btree(FILE* file, btnode* this_node);
btnode* find_in_btree(btnode* this_node, prefix elem);
btnode* insert_in_btree(btnode* this_node, prefix elem);

#endif























































