#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "itable.h"
#include "constants.h"

/* Global incoming table */
itable incoming_table;

/*********************************************
 * insert_ientry                             *
 *     inserts given address/mask            *
 *     and interface in incoming table       * 
 *     input: address, mask and interface    *
 *     output: void                          *
 *********************************************/
void insert_ientry(prefix SAS, __u32 interface)
{
  int i;
  itentry* temp = NULL;
  /* Check if more entries need to be allocated */
  if (incoming_table.length == incoming_table.limit -1)
    {
      /* Double the size */
      temp = malloc(incoming_table.limit*2*sizeof(itentry));
      for(i=0;i<incoming_table.length;i++)
	{
	  temp[i].source = incoming_table.entries[i].source;
	  temp[i].interface = incoming_table.entries[i].interface;
	}
      free(incoming_table.entries);
      incoming_table.entries = temp;
      incoming_table.limit *= 2;
    }
  incoming_table.entries[incoming_table.length].source.address = SAS.address;
  incoming_table.entries[incoming_table.length].source.mask = SAS.mask;
  incoming_table.entries[incoming_table.length].interface = interface;
  incoming_table.length++;
}

/*********************************************
 * remove_ientry                             *
 *     deletes given address/mask            *
 *     from incoming table                   * 
 *     input: address, mask                  *
 *     output: void                          *
 *********************************************/
void remove_ientry(prefix SAS)
{
  int i, overwrite = 0;

  for (i=0;i<incoming_table.length;i++)
    {
      /* Move all entries after the one that is deleted
	 so to avoid holes in incoming table */
      if (overwrite == 1)
	{
	  incoming_table.entries[i-1].source.address = incoming_table.entries[i].source.address;
	  incoming_table.entries[i-1].source.mask = incoming_table.entries[i].source.mask;
	  incoming_table.entries[i-1].interface = incoming_table.entries[i].interface;
	}
      if (incoming_table.entries[i].source.address == SAS.address && incoming_table.entries[i].source.mask == SAS.mask)
	overwrite = 1;
    }
  if (overwrite == 1)
    incoming_table.length--;
}

/*********************************************
 * print_itable                              *
 *     prints incoming table into a string   *
 *     input: void                           *
 *     output: string                        *
 *********************************************/
char*  print_itable()
{
  int i, pos = 0;
  char tempd[50],tempn[50];
  char *result = malloc((incoming_table.length+1) * MED_STRING_LENGTH);
  struct in_addr ina;

  if (incoming_table.length == 0)
    {
      sprintf(result,"\nIncoming table is empty\n\n");
      return result;
    }
  pos = sprintf(result, "\nSource \t\tInterface \t\n");
  for (i=0;i<incoming_table.length;i++)
    {
      ina.s_addr = incoming_table.entries[i].source.address;
      sprintf(tempd,"%s/%d",inet_ntoa(ina),incoming_table.entries[i].source.mask);
      ina.s_addr = incoming_table.entries[i].interface;
      sprintf(tempn,"%s",inet_ntoa(ina));
      pos += sprintf(result + pos, "%-16s%-16s\n", tempd,tempn);
    }
  sprintf(result + pos, "\n");
  return result;
}

/*********************************************
 * initialize_itable                         *
 *     initializes incoming table,           *
 *     input: void                           *
 *     output: void                          *
 *********************************************/
void initialize_itable()
{
  int i;
  incoming_table.length = 0;
  incoming_table.entries = (itentry*) malloc(MAX_ITABLE_LENGTH*sizeof(itentry));
  incoming_table.limit = MAX_ITABLE_LENGTH;
}

/*********************************************
 * find_in_itable                            *
 *     Finds entry in table that matches     *
 *     desired prefix exactly                *
 *     input: prefix                         *
 *     output: index in table (-1 not found) *
 *********************************************/
int find_in_itable(prefix address)
{
  int i;
  __u32 temp;
  if (incoming_table.length == 0)
    return -1;
  for (i=0;i<incoming_table.length;i++)
    {
      if ((incoming_table.entries[i].source.mask == address.mask) && (incoming_table.entries[i].source.address == address.address)) 
	return i;
    }
  return -1;
}

/*********************************************
 * change_interface                          *
 *     Changes incoming interface associated * 
 *     with given entry                      *
 *     input: index of entry, interface      *
 *     output: void                          *
 *********************************************/
void change_interface(int index, __u32 interface)
{
  incoming_table.entries[index].interface = interface;
}









