#include <time.h>

#include "ftable.h"
#include "constants.h"
#include "fwtable_monitor.h"

char* state_array[2]={"TODO","DONE"};

/* Global forwarding table */
ftable forwarding_table;

/*********************************************
 * insert_fentry                             *
 *     inserts given address/mask and nexthop*
 *     in forwarding table                   * 
 *     input: address, mask and nexthop      *
 *     output: void                          *
 *********************************************/
void insert_fentry(char* address, int mask, char* nexthop)
{
  int i;
  ftentry* temp;
  __u32 l_address=inet_addr(address); 
  __u32 l_nexthop=inet_addr(nexthop);
  /* Check if more entries need to be allocated */
  if (forwarding_table.length == forwarding_table.limit -1)
    {
      /* Double the size */
      temp = malloc(forwarding_table.limit*2*sizeof(ftentry));
      for(i=0;i<forwarding_table.length;i++)
	{
	  temp[i].destination = forwarding_table.entries[i].destination;
	  temp[i].nexthop = forwarding_table.entries[i].nexthop;
	  temp[i].entry_state = forwarding_table.entries[i].entry_state;
	  temp[i].timestamp = forwarding_table.entries[i].timestamp;
	  temp[i].seqnum = forwarding_table.entries[i].seqnum;
	}
      free(forwarding_table.entries);
      forwarding_table.entries = temp;
      forwarding_table.limit *= 2;
    }
  forwarding_table.entries[forwarding_table.length].destination.address = l_address;
  forwarding_table.entries[forwarding_table.length].destination.mask = mask;
  forwarding_table.entries[forwarding_table.length].nexthop = l_nexthop;
  if (l_nexthop!=-1)
    forwarding_table.entries[forwarding_table.length].entry_state = TODO;
  else
    forwarding_table.entries[forwarding_table.length].entry_state = DONE;
  forwarding_table.entries[forwarding_table.length].timestamp = 0;
  forwarding_table.entries[forwarding_table.length].seqnum = 0;
  forwarding_table.length++;
}

/*********************************************
 * remove_fentry                             *
 *     deletes given address/mask            *
 *     from forwarding table                 * 
 *     input: address, mask                  *
 *     output: void                          *
 *********************************************/
void remove_fentry(char* address, int mask)
{
  int i, overwrite = 0;
  __u32 l_address=inet_addr(address); 

  for (i=0;i<forwarding_table.length;i++)
    {
      /* Move all entries after the one that is deleted
	 so to avoid holes in forwarding table */
      if (overwrite == 1)
	{
	  forwarding_table.entries[i-1].destination.address = forwarding_table.entries[i].destination.address;
	  forwarding_table.entries[i-1].destination.mask = forwarding_table.entries[i].destination.mask;
	  forwarding_table.entries[i-1].nexthop = forwarding_table.entries[i].nexthop;
	  forwarding_table.entries[i-1].entry_state = forwarding_table.entries[i].entry_state;
	  forwarding_table.entries[i-1].timestamp = forwarding_table.entries[i].timestamp;
	  forwarding_table.entries[i-1].seqnum = forwarding_table.entries[i].seqnum;
	}
      if (forwarding_table.entries[i].destination.address == l_address 
	  && forwarding_table.entries[i].destination.mask == mask)
	overwrite = 1;
    }
  if (overwrite == 1)
    forwarding_table.length--;
}

/*********************************************
 * process_ft_update                         *
 *     parse a string containing ft update   *
 *     and update the table                  *
 *     string contains several fields        *
 *     separated by ; each field has address *
 *     in dotted notation, mask and nexthop  *
 *     and int flag if it is deleted entry;  *
 *     those are separated by space          *
 *     Update ends with |                    *
 *     input: update as string               *
 *     output: void                          *
 *********************************************/
void process_ft_update(char* update)
{
  int i,j;
  int mask, deleted;
  char tempa[50],tempn[50], tempm[3],tempd[2];
  if (update == NULL)
    return;

  for(i=0;update[i]!='|';i++)
    {
      /* Take out data from one field */
      while(update[i]!=';')
	{
	  for(j=0;update[i]!=' ' && update[i]!=';';tempa[j++]=update[i++]);
	  tempa[j]=0;
	  if (update[i]==' ')
	    i++;
	  for(j=0;update[i]!=' ' && update[i]!=';';tempm[j++]=update[i++]);
	  tempm[j]=0;
	  if (update[i]==' ')
	    i++;
	  for(j=0;update[i]!=' ' && update[i]!=';';tempn[j++]=update[i++]);
	  tempn[j]=0;
	  if (update[i]==' ')
	    i++;
	  for(j=0;update[i]!=' ' && update[i]!=';';tempd[j++]=update[i++]);
	  tempd[j]=0;	  	 
	}
      if (strcmp(tempa,"default")==0)
	strcpy(tempa,"0.0.0.0");
      if (strlen(tempm)==0)
	mask = 32;
      else
	mask = atoi(tempm);
      if (strlen(tempd)==0)
	deleted = 0;
      else
	deleted = atoi(tempd);
      if (deleted==0)
	insert_fentry(tempa,mask,tempn); 
      else
	remove_fentry(tempa,mask);
    }
  /* Release memory */
  free(update);
}

/*********************************************
 * print_ftable                              *
 *     prints forwarding table into a string *
 *     input: void                           *
 *     output: string                        *
 *********************************************/
char* print_ftable()
{
  int i, pos = 0;
  char tempd[50],tempn[50];
  struct in_addr ina;
  char* ftable_result = malloc((forwarding_table.length+1) * MED_STRING_LENGTH);
  if (forwarding_table.length == 0)
    {
      sprintf(ftable_result,"\nForwarding table is empty\n\n");
      return ftable_result;
    }
  pos = sprintf(ftable_result, "\nDestination \t\tNexthop \t\tState \tTimestamp \tSeqnum\n");
  for (i=0;i<forwarding_table.length;i++)
    {
      ina.s_addr = forwarding_table.entries[i].destination.address;
      if(forwarding_table.entries[i].destination.address == 0)
	strcpy(tempd,"0.0.0.0/0");
      else
	sprintf(tempd,"%s/%d",inet_ntoa(ina),forwarding_table.entries[i].destination.mask);
      if (forwarding_table.entries[i].nexthop==-1)
	sprintf(tempn,"self");
      else
	{
	  ina.s_addr = forwarding_table.entries[i].nexthop;
	  sprintf(tempn,"%s",inet_ntoa(ina));
	}
      pos += sprintf(ftable_result + pos, "%-16s \t%-16s \t%-s \t%-10d \t%-4d\n", 
		     tempd,tempn,state_array[forwarding_table.entries[i].entry_state],
		     forwarding_table.entries[i].timestamp, forwarding_table.entries[i].seqnum);
    }
  sprintf(ftable_result + pos, "\n");
  return ftable_result;
}

/*********************************************
 * initialize_ftable                         *
 *     initializes forwarding table,         *
 *     by reading kernel table               *
 *     Effectively just calls interface      *
 *     function that does this               *
 *     input: void                           *
 *     output: void                          *
 *********************************************/
void initialize_ftable()
{
  int i;
  forwarding_table.length = 0;
  forwarding_table.entries = malloc(MAX_FTABLE_LENGTH*sizeof(ftentry));
  forwarding_table.limit = MAX_FTABLE_LENGTH;
  process_ft_update(get_fwtable());
}

/*********************************************
 * find_in_ftable                            *
 *     Finds entry in table that matches     *
 *     desired prefix                        *
 *     (not necessarily exact match)         *
 *     input: prefix                         *
 *     output: index in table (-1 not found) *
 *********************************************/
int find_in_ftable(prefix address)
{
  int i;
  __u32 temp;
  if (forwarding_table.length == 0)
    return -1;
  for (i=0;i<forwarding_table.length;i++)
    {
      if (forwarding_table.entries[i].destination.mask != address.mask)
	continue;
      else 
	{
	  temp = (__u32)(pow(2,32)-1) - (__u32)(pow(2,32-address.mask)-1);
	  if ((ntohl(forwarding_table.entries[i].destination.address) & temp) == (ntohl(address.address) & temp))
	    return i;
	}
    }
  return -1;
}






























