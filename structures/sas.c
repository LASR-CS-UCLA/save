#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include "address.h"
#include "ftable.h"
#include "constants.h"


/* Global source address set */
address_set SAS;

/*********************************************
 * print_SAS                                 *
 *     Prints out addresses from SAS         *
 *     input: void                           *
 *     output: string holding the result     *
 *********************************************/
char* print_SAS()
{
  int i, pos = 0;
  char* result = malloc((SAS.length+1) * MED_STRING_LENGTH);
  struct in_addr ina;
  if (SAS.length == 0)
    {
      sprintf(result, "\nSource address set is empty\n\n");
      return result;
    }
  pos += sprintf(result, "\nDestination\tMask\n");
  for(i=0;i<SAS.length;i++)
    {
      ina.s_addr = SAS.set[i].address;
      pos += sprintf(result+pos, "%-16s%-3d\n",inet_ntoa(ina),SAS.set[i].mask);
    }
  sprintf(result + pos,"\n");
  return result;
}

/*********************************************
 * initialize_SAS                            *
 *     Initializes SAS from file specified   *
 *     in save.config                        *
 *     input: void                           *
 *     output: void                          *
 *********************************************/
void initialize_SAS()
{
  /* Later add addresses of interfaces to SAS */
  int i, mask;
  FILE* sas_file;
  char address[MED_STRING_LENGTH];
  SAS.set = malloc(MAX_FTABLE_LENGTH * sizeof(prefix));
  SAS.length = 0;

  sas_file = fopen(SAS_FILE,"r");
  if (sas_file == NULL)
    return;
  
  /* Read SAS specifications and initialize SAS */
  while(!feof(sas_file))
    {
      fscanf(sas_file, "%s %d",address, &mask);
      if (feof(sas_file))
	break;
      SAS.set[SAS.length].address = inet_addr(address);
      SAS.set[SAS.length].mask = mask;
      SAS.length++;
    }
}

