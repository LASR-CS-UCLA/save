#include <stdio.h>
#include <linux/types.h>
#include <stdlib.h>
#include <string.h>

#include "itree.h"
#include "ftable.h"
#include "constants.h"

/* Global source address set */
extern address_set SAS;

/* Global incoming tree */
itree incoming_tree;
extern FILE* reclog;

/*********************************************
 * initialize_itree                          *
 *     initializes incoming tree             *
 *     input: void                           *
 *     output: void                          *
 *********************************************/
void initialize_itree()
{
  int i;
  btnode* temp_node;

  /* Allocate the root node and copy SAS in the source space of that node */
  incoming_tree.root = (itnode*) malloc(sizeof(itnode));
  copy_address_set(&(incoming_tree.root->source), &SAS); 
  incoming_tree.root->num_children = 0;
  incoming_tree.root->interface = 0;
  incoming_tree.root->parent = NULL;
  incoming_tree.address_tree = NULL;
  incoming_tree.nodes = 1;
  /* Insert addresses from SAS in address tree */
  for(i=0;i<SAS.length;i++)
    {
      temp_node = insert_in_btree(incoming_tree.address_tree,SAS.set[i]);
      if (i == 0)
	incoming_tree.address_tree = temp_node;
      temp_node->inc_node = incoming_tree.root;
    }
  /* Initialize incoming table */
  initialize_itable();
}

/*********************************************
 * print_itnode                              *
 *     Prints subtree starting at given node *
 *     in preorder fashion                   *
 *     indicating parent-child relationship  *
 *     by tabulation of output lines         *
 *     If flag expand is set to 0 prints     *
 *     only the given node, otherwise        *
 *     prints the whole subtree              *  
 *     input: inc node ptr, level for tab,   *
 *            output string, length of       *
 *            output, expand flag            *
 *     output: void                          *
 *********************************************/
void print_itnode(itnode* this_node, int level, char* result, int* pos, int expand)
{
  struct in_addr ina;
  char address[50], interface[50];
  int i, j;

  /* Print number of tab characters indicated by level */
  for (i=0;i<level;i++)
    *pos += sprintf(result+(*pos),"\t");
  /* Get interface associated with this node */
  ina.s_addr = this_node->interface;
  strcpy(interface, inet_ntoa(ina));
  *pos += sprintf(result+(*pos),"Source address space: ");
  for (i=0;i<this_node->source.length;i++)
    {
      ina.s_addr = this_node->source.set[i].address;
      strcpy(address, inet_ntoa(ina));
      if (i!=this_node->source.length-1)
	*pos += sprintf (result+(*pos)," %s/%d, ", address, this_node->source.set[i].mask);
      else
	*pos += sprintf (result+(*pos)," %s/%d\n", address, this_node->source.set[i].mask);
    }
  for (i=0;i<level;i++)
    *pos += sprintf(result+(*pos),"\t");
  *pos += sprintf(result+(*pos),"children %d interface %s \n", this_node->num_children, interface);

  /* Traverse children if required */
  if (expand == 1)
    for (i=0;i<this_node->num_children;i++)
      print_itnode(this_node->children[i],level+1, result, pos, expand);
}

/*********************************************
 * remove_child_address                      *
 *     Removes a child from a parent         *
 *     copies all child addresses so to avoid*
 *     holes in children array               *
 *     input: parent inc node ptr,           *
 *            child inc node ptr             *
 *     output: void                          *
 *********************************************/
void remove_child_address(itnode* parent, itnode* child)
{
  int i, found = 0;
  
  /* Overwrite given child node with following nodes */
  for (i=0;i<parent->num_children;i++)
  {
    if (found)
      parent->children[i-1] = parent->children[i];
    if (parent->children[i] == child)
      found = 1;
  }

  /* Reduce number of children */
  if (found == 1)
    {
    parent->num_children --;
    }
}

/*********************************************
 * print_itree                               *
 *     Prints the whole tree                 *
 *     input: void                           *
 *     output: void                          *
 *********************************************/
char* print_itree()
{
  char* result = malloc(incoming_tree.nodes * MAX_FTABLE_LENGTH);
  if (incoming_tree.root == NULL)
    {
      sprintf(result,"\nIncoming tree is empty\n\n");
      return result;
    }
  int len = sprintf(result, "\n");;
  print_itnode(incoming_tree.root, 0, result, &len, 1);
  sprintf(result + len,"\n");
  return result;
}


/*********************************************
 * adjust_tree_and_table                     *
 *     Using SAVE update adjust incoming     *
 *     tree and table                        *
 *     input: SAVE_update ptr                *
 *     output: void                          *
 *********************************************/
void adjust_tree_and_table(SAVE_update* su)
{
  int i,j, k, same, index;
  unsigned int *locator;
  struct in_addr ina;
  btnode* found = NULL, *temp = NULL;
  itnode* parent = incoming_tree.root, *temp_i = NULL;
  address_set result;
  prefix p;
  __u32 interface;

  /* Allocate space for addresses in possible new node */
  result.set = (prefix*) malloc(MAX_FTABLE_LENGTH * sizeof(prefix));
  locator = (unsigned int*) malloc(MAX_FTABLE_LENGTH * sizeof(unsigned int));
  for(i=su->asv.length-1;i>=0;i--)
    {
       /* First see if node already exists 
	 Here we have to take care about each address from address set 
	 If it is found we have to resolve priority issues,
	 otherwise we just handle the whole set received
      */
      temp_i = NULL;
      result.length = 0;
      for(j=0;j<su->asv.vector[i].length;j++)
	{
	  locator[j] = 0;
	  p.address = su->asv.vector[i].set[j].address;
	  p.mask = su->asv.vector[i].set[j].mask;
	  /* Look for prefix in address tree */
	  found = find_in_btree(incoming_tree.address_tree, p);
	    if (found == NULL)
	    {
	      /* Definitely new node, needs to be added to the tree */
	      result.set[result.length].address = p.address;
	      result.set[result.length].mask = p.mask;
	      result.length++;
	    }
	    else
	      {
		/* Resolve priority issues and if we won place
		   this address space in result set
		   otherwise remember this address.
		   For now we just remember this address.
		*/
		locator[j] = (unsigned int) found->inc_node;
	      }
	}     
      /* Check if node is found or not, for now skip partially
	 found nodes */
      same = 1;
      for(j=0;j<su->asv.vector[i].length;j++)
	      for(k=j+1;k<su->asv.vector[i].length;k++)
		if (locator[j] != locator[k])
		  /* partially found set, handle this later,
		     this can prove to be pretty hard logically */
		  same = 0;
      if (result.length > 0)
	{
	  /* Create a new node in tree */
	  parent->children[parent->num_children] = (itnode*) malloc(sizeof(itnode));
	  copy_address_set(&parent->children[parent->num_children]->source,&result);
	  parent->children[parent->num_children]->interface = su->interface;
	  parent->children[parent->num_children]->parent = parent;
	  incoming_tree.nodes ++;

	  /* Insert new addresses in address tree */ 
	  for (k=0;k<result.length;k++)
	  {
	    ina.s_addr = result.set[k].address;
	    temp = insert_in_btree(incoming_tree.address_tree, result.set[k]);
	    if (temp!= NULL)
	      temp->inc_node = parent->children[parent->num_children];
	    insert_ientry(result.set[k], su->interface);
	  }

	  /* Link new node to current parent node (one we processed in last round,
	     or the root */
	  parent->num_children++;
	  parent = parent->children[parent->num_children-1];
	}
      else 
	{
	  /* Whole address set is found in some node in incoming tree */
	  temp_i = (itnode*) locator[0];

	  /* This node has different parent than it should considered the update,
	     therefore it needs to be relinked */
	  if ((temp_i->parent) && (i != su->asv.length-1) && (temp_i->parent != parent))
	    {
	      remove_child_address(temp_i->parent, temp_i);
	      temp_i->parent = parent;
	      parent->children[parent->num_children++] = temp_i;
	      
	      /* Update incoming table with new interface info */
	      if (temp_i->interface != su->interface)
		{
		  temp_i->interface = su->interface;
		  for(i=0;i<temp_i->source.length;i++)
		    {
		      index = find_in_itable(temp_i->source.set[i]);
		      if (index != -1)
			{
			  change_interface(index, su->interface);
			}
		    }
		}
	    }
	  parent = temp_i;
	}
    }
}
























