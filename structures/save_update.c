#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <math.h>
#include <stdlib.h>

#include "save_update.h"
#include "constants.h"
#include "save.h"

/*********************************************
 * print_SAVE_update                         *
 *     Prints contents of SAVE update        *
 *     input: output file, SAVE_update ptr   *
 *     output: void                          *
 *********************************************/
void print_SAVE_update(FILE* file, SAVE_update* su)
{
  int i,j;
  struct in_addr dinadr;
  fprintf(file,"SAVE version: %d\n",su->SAVE_version);
  fprintf(file,"seqnum: %d\n",su->seqnum);
  dinadr.s_addr = htonl(su->destination.address); 
  fprintf(file,"Destination address space: %s/%d\n",inet_ntoa(dinadr),su->destination.mask); 
  fprintf(file,"ASV:\n"); 
  print_address_set(file,&su->asv);
  fprintf(file,"Appendable:%d\n",(int)su->appendable);
  fflush(file);
}

/*********************************************
 * SU_to_string                              *
 *     Converts SAVE update to string        *
 *     input: SAVE_update ptr, output string *
 *            ptr, length of string ptr      *
 *     output: void                          *
 *********************************************/
void SU_to_string(SAVE_update* su, unsigned char** save_update, int* len)
{

  int i, j, tlen, power, t, k;
  unsigned char* temp = malloc(LONG_STRING_LENGTH);
  unsigned char* hold;
  *save_update = temp;
  *len = 0;

  /* encode SAVE version in 1 byte */
  temp[*len] = (unsigned char) SAVE_VERSION;
  (*len)++;

  /* convert sequence number in 4 bytes */
  tlen = 4;
  power = (int) pow(256,tlen-1);
  t = su->seqnum;
  for (i=0;i<tlen;i++)
  {
    temp[*len+i]= (unsigned char)(t/power);
    t = t % power;
    power/=256;
  }
  *len += tlen;

  /* convert destination address in 4 bytes 
     should be more for IPv6 */
  tlen = 4;
  power = (int) pow(256,tlen-1);
  t = su->destination.address;
  for (i=0;i<tlen;i++)
  {
    temp[*len+tlen-i-1]= (unsigned char)(t/power);
    t = t % power;
    power/=256;
  }
  *len += tlen;

  /* convert destination mask in 1 byte */
  temp[*len] = (unsigned char) su->destination.mask;
  (*len)++;

  /* convert ASV length in 1 byte */
   temp[*len] = (unsigned char) su->asv.length;
  (*len)++;

  /* convert each ASV element in byte array and add it to temp */
  for(i=0;i<su->asv.length;i++)
  {
    /*convert length of i-th address set in 1 byte */
    temp[*len] = (unsigned char) su->asv.vector[i].length;
    (*len)++;

   for(j=0;j<su->asv.vector[i].length;j++)
     {
       /* encode address for prefix in 4 bytes */
       tlen = 4;
       power = (int) pow(256,tlen-1);
       t = su->asv.vector[i].set[j].address;
       for (k=0;k<tlen;k++)
	 {
	   temp[*len+tlen-k-1]= (unsigned char)(t/power);
	   t = t % power;
	   power/=256;
	 }
       *len += tlen;
       
       /* encode mask in 1 byte */
       temp[*len] = (unsigned char) su->asv.vector[i].set[j].mask;
       (*len)++;
     }
  }
  
  /* convert appendable field into 1 byte */
   temp[*len] = (unsigned char) su->appendable;
  (*len)++;
}
