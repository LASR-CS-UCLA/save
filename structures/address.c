#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <math.h>
#include <stdlib.h>
#include "address.h"
#include "constants.h"

/* Global source address set */
address_set SAS;

/*********************************************
 * print_prefix                              *
 *     Prints out prefix/mask                *
 *     input: output file, prefix ptr        *
 *     output: void                          *
 *********************************************/
void print_prefix(FILE* file, prefix* p) 
{
  struct in_addr ina;
  ina.s_addr = p->address;
  fprintf(file, "%s/%d",inet_ntoa(ina),p->mask);
  return;
}

/*********************************************
 * print_address_set                         *
 *     Prints out addresses from the set     *
 *     separated by commas                   *
 *     input: output file, address_set ptr   *
 *     output: void                          *
 *********************************************/
void print_address_set(FILE* file, address_set* as)
{
  int i;
  if (as->length == 0)
    fprintf(file,"Empty ");
  else
    {
      for(i=0;i<as->length;i++)
	{
	  print_prefix(file, &as->set[i]);
	  if (i < as->length-1)
	    fprintf(file, ", ");
	}
    }
  return;
}

/*********************************************
 * print_ASV                                 *
 *     Prints out address sets from ASV      *
 *     input: output file, ASV ptr           *
 *     output: void                          *
 *********************************************/
void print_ASV(FILE* file, ASV* asv)
{
  int i;
  if (asv->length == 0)
    fprintf(file,"Empty ");
  else
    {
      for(i=0;i<asv->length;i++)
	{
	  print_address_set(file, &asv->vector[i]);
	  fprintf(file, "\n");
	}
    }
  return;
}

/*********************************************
 * copy_address_set                          *
 *     Copies one address set, reserving     *
 *     the space if needed                   *
 *     input: dest, src address_set ptr      *
 *     output: void                          *
 *********************************************/
void copy_address_set(address_set *a1, address_set* a2) 
{
  int i;
  if (a1->set != NULL)
    free(a1->set);
  a1->set = (prefix *) malloc(a2->length * sizeof(prefix));
  for (i=0;i<a2->length;i++)
    a1->set[i] = a2->set[i];
  a1->length = a2->length;
}

/*********************************************
 * copy_ASV                                  *
 *     Copies one ASV, reserving the space   *
 *     if needed                             *
 *     input: dest, src ASV                  *
 *     output: void                          *
 *********************************************/
void copy_ASV(ASV *a1, ASV* a2) 
{
  int i;
  if (a1->vector != NULL)
    free(a1->vector);
  a1->vector = (address_set *) malloc(a2->length * sizeof(address_set));
  for (i=0;i<a2->length;i++)
    copy_address_set(&a1->vector[i], &a2->vector[i]);
  a1->length = a2->length;
}

/*********************************************
 * shrink_set                                *
 *     Tries to combine prefixes in a set    *
 *     in one prefix with shorter mask       *
 *     All prefixes in the set must have     *
 *     same mask length                      *
 *     input: address set prt                *
 *     output: prefix (0/0 if failed)        *
 *********************************************/
prefix shrink_set(address_set* as)
{
  prefix a;
  int i, j, found = -1;
  __u32 temp, temps;

  a.address = 0;
  a.mask = 0;
  
  /* Single address in a set */
  if (as->length == 1)
    return a;
  for(i=0;i<as->length;i++)
    {
      a = as->set[i];

      /* Current and shorter mask */
      temp = (__u32)(pow(2,32)-1) - (__u32)(pow(2,32-a.mask)-1);
      temps = (__u32)(pow(2,32)-1) - (__u32)(pow(2,32-a.mask+1)-1);
      for(j=i+1;j<as->length;j++)
	{
	  if(((ntohl(a.address) & temp) != (ntohl(as->set[j].address) & temp))
	     && ((ntohl(a.address) & temps) == (ntohl(as->set[j].address) & temps)))
	    {
	      /* those two addresses can be merged */
	      found = i;
	      break;
	    }
	}
    }
  if (found != -1)
    {
      a.address = as->set[found].address;
      a.mask = as->set[found].mask-1;
    }
  return a;
}

/*********************************************
 * get_random_address                        *
 *     Generated random address from         * 
 *     the prefix, avoiding 0 or 255         *
 *     in last byte                          *
 *     input: prefix                         *
 *     output: random address                *
 *********************************************/
__u32 get_random_address(prefix p)
{
  int rest = 32 - p.mask;
  __u32 rand_num;
  struct in_addr ina;
  long max_address = (long)pow(2,32)-1;
  long temp_address = max_address << rest;
  long base = ntohl(p.address) & temp_address;

  rand_num = (__u32)(rand() % ((int)pow(2,rest)-1));
  ina.s_addr = rand_num + base;

  base += rand_num;
  /* check if last byte is 0 */
  if ((base & (__u32)255) == (__u32)0)
    base ++;

  /* check if last byte is 255 */
  if ((base & (__u32) 255) == (__u32)255)
    base --;

  /* default address */
  if (p.address == 0)
    return p.address; 
  else
    return (__u32)ntohl(base);
}



















