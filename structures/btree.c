#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>

#include "btree.h"

/*********************************************
 * print_btree                               *
 *     Recursive function that prints        *
 *     the binary tree inorder               * 
 *     input: output file, btnode ptr        *
 *     output: void                          *
 *********************************************/
void print_btree(FILE* file, btnode* this_node)
{
  struct in_addr ina;
  if (this_node == NULL) 
    return;
  print_btree(file,this_node->left);
  ina.s_addr = this_node->IPA.address;
  fprintf(file," %s/%d inc node %ld ", inet_ntoa(ina), this_node->IPA.mask, this_node->inc_node);
  print_btree(file,this_node->right);
}

/*********************************************
 * find_in_btree                             *
 *     Recursive function that finds         *
 *     the prefix in binary tree             * 
 *     input: btnode ptr, searched prefix    *
 *     output: btnode ptr (0 - not found)    *
 *********************************************/
btnode* find_in_btree(btnode* this_node,prefix elem)
{
  if (this_node == NULL) 
    return NULL;

  /* Compare addresses */
  if (htonl(this_node->IPA.address) == htonl(elem.address))
    {
      /* Compare masks */
      if(this_node->IPA.mask == elem.mask)
	return this_node;
      else if (this_node->IPA.mask < elem.mask) 
	return find_in_btree(this_node->right, elem);
      else
	return find_in_btree(this_node->left, elem);
    }
  else if (htonl(this_node->IPA.address) < htonl(elem.address))
    return find_in_btree(this_node->right, elem);
  else
    return find_in_btree(this_node->left, elem);
}

/*********************************************
 * insert_in_btree                           *
 *     Recursive function that inserts       *
 *     the prefix in binary tree             * 
 *     input: btnode ptr, new prefix         *
 *     output: new btnode ptr (0 - duplicate)*
 *********************************************/
btnode* insert_in_btree(btnode* this_node, prefix elem)
{
  /* Create root */
  if (this_node == NULL) 
    {
      this_node = (btnode*) malloc(sizeof(btnode));
      this_node->IPA = elem;
      this_node->left = NULL;
      this_node->right = NULL;
      return this_node;
    }
  if (htonl(this_node->IPA.address) == htonl(elem.address))
    {
      if(this_node->IPA.mask == elem.mask)
	/* Found duplicate */
	return NULL;
      else if (this_node->IPA.mask < elem.mask) 
	{
	  if (this_node->right == NULL)
	    {
	      this_node->right = insert_in_btree(this_node->right, elem);
	      return this_node->right;
	    }
	  else
	    return insert_in_btree(this_node->right, elem);
	}
      else
	{
	  if (this_node->left == NULL)
	    {
	      this_node->left = insert_in_btree(this_node->left, elem);
	      return this_node->left;
	    }
	  else
	    return insert_in_btree(this_node->left, elem);
	}
    }
  else if (htonl(this_node->IPA.address) < htonl(elem.address))
    {
      if (this_node->right == NULL)
	{
	  this_node->right = insert_in_btree(this_node->right, elem);
	  return this_node->right;
	}
      else
	return insert_in_btree(this_node->right, elem);
    }
  else
    {
      if (this_node->left == NULL)
	{
	  this_node->left = insert_in_btree(this_node->left, elem);
	  return this_node->left;
	}
      else
	return insert_in_btree(this_node->left, elem);
    }
}









