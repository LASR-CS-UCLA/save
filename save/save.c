/****************************************************************
 *	SAVE server - processes SAVE packets from kernel queue,	*
 * 	updates SAVE tree and table and, if needed,             *
 *      re-injects them into network                            *
 *      It also generates SAVE updates when needed.             *
 ****************************************************************/
 
#include <stdio.h> 
#include <signal.h> 
#include <stdlib.h> 
#include <sys/errno.h> 
#include <string.h> 
#include <sys/types.h> 
#include <sys/wait.h> 
#include <netinet/in.h> 
#include <sys/socket.h> 
#include <sys/wait.h> 
#include <arpa/inet.h> 
#include <unistd.h> 
#include <sys/time.h>
#include <sys/select.h>
#include <pthread.h>
#include <netdb.h> 
#include <linux/ip.h>
#include <math.h>

#include "itable.h"
#include "itree.h"
#include "save.h"
#include "constants.h"
#include "server.h"
#include "ftable.h"
#include "qmon.h"
#include "fwtable_monitor.h"

/* Global forwarding table */
extern ftable forwarding_table;

/* Address set associated with this router */
extern address_set SAS;

/* Some thread related variables */
pthread_mutex_t count_mutex = PTHREAD_MUTEX_INITIALIZER; 
int thread_id[4] = {0,1,2,3};

/****************************************************************
 * modify_and_send_SAVE_update                                  *
 *      Modifies SAVE update by splitting it and changing	*
 *      destination address space if necessary                  *
 *      and appending its own SAS if needed.                    *
 *      Then update is forwarded to next hop.                   *
 *      input: address_set ptr holding all destination ranges to*
 *             cover, received SAVE_update ptr                  *
 *      output: void                                            *
 ****************************************************************/ 
void modify_and_send_SAVE_update(address_set *as, SAVE_update *su)
{
  SAVE_update ru;
  ASV suv;
  int i, j, index, sockfd;
  struct hostent *he; 
  struct sockaddr_in their_addr; 	 
  char* temp; 
  char name[100]; 
  struct iphdr* header; 
  unsigned char* save_update; 
  int len; 

  /* Set up a RAW socket */
  if ((sockfd = socket(AF_INET, SOCK_RAW, SAVE_PROTO)) == -1)  
  { 
    perror("socket"); 
    exit(1); 
  } 
	
  /* intialize IP header fields */
  their_addr.sin_family = AF_INET;    
  bzero(&(their_addr.sin_zero), 8);      	

  temp = malloc(80);  
  header = (struct iphdr*) temp; 
  header->protocol = 200; 

  /* Start modifying the existing update.
     Old update is actually preserved for multiple splits
     and new update is generated every time */
  if (su->appendable)
    suv.length = su->asv.length + 1;
  else
    suv.length = su->asv.length;
  suv.vector = malloc(suv.length*sizeof(address_set));
  for(i=0;i<suv.length;i++)
    suv.vector[i].set = 0;
  for(j=0;j<su->asv.length;j++)
    {   
      copy_address_set(&suv.vector[j],&su->asv.vector[j]);
    }
  if (su->appendable)
    copy_address_set(&suv.vector[j],&SAS);
  ru.asv = suv;
  ru.appendable = su->appendable;
  ru.SAVE_version = su->SAVE_version;
  ru.seqnum = su->seqnum;
  /* copy priority here */
  for(i=0;i<as->length;i++)
    {
      /* Here we could optimize for common next hop but htis is left for later implementation 
	 Also, for superset, we should actually keep su->destination, and not take one from
	 as. This should be changed.
       */
      ru.destination.address = ntohl(as->set[i].address);
      ru.destination.mask = as->set[i].mask;
      index = find_in_ftable(as->set[i]);
      if (su->appendable)
	{
	  /* If we will generate new update very soon, let's do it now */
	  if (time(0) - forwarding_table.entries[index].timestamp < BROADCAST_THRESHOLD)
	    {
	      forwarding_table.entries[index].timestamp = time(0);
	      forwarding_table.entries[index].seqnum++;
	    }
	  else
	    ru.appendable = (char)0;
	}
      ru.interface = forwarding_table.entries[index].nexthop;
      ru.destination.address = htonl(ru.destination.address);
      their_addr.sin_addr.s_addr = get_random_address(ru.destination);  
      ru.destination.address = ntohl(su->destination.address);
      if (their_addr.sin_addr.s_addr == 0)
	{
	  ru.destination.mask = su->destination.mask;
	  their_addr.sin_addr.s_addr = get_random_address(ru.destination);
	  ru.destination.address = ntohl(su->destination.address);
	}
      /* Convert new update to string */
      SU_to_string(&ru, &save_update, &len);
      if (sendto(sockfd, save_update, len, 0, (struct sockaddr*)(&their_addr),sizeof(struct sockaddr)) == -1)
	{        
	  perror("send");
	  close(sockfd);
	  exit(0);
	} 
    }
  close(sockfd);
}

/****************************************************************
 * forward_SAVE_update                                          *
 *      Decides if SAVE update needs to be forwarded or not.    *
 *      Examines forwarding table to identify all subsets and   *
 *      supersets of SAVE_update destination field. Then        *
 *      it is decided for which sets the SAVE_update will be    *
 *      forwarded.                                              *
 *      input: received SAVE_update ptr                         *
 *      output: void                                            *
 ****************************************************************/ 
void forward_SAVE_update(SAVE_update* su)
{
  int i, j, k, len, exact;
  prefix das, ra;
  struct in_addr ina;
  char* save_update;
  address_set subset, superset, result, ss[33];
  __u32 temp1, temp2;
  /* Reserve space for subsets and supersets of destination range
     and also for exact match */
  subset.length = 0;
  subset.set = malloc (forwarding_table.length * sizeof(prefix));
  result.length = 0;
  result.set = malloc (forwarding_table.length * sizeof(prefix));
  superset.length = 0;
  superset.set = malloc (sizeof(prefix));
  das.address = su->destination.address;
  das.mask = su->destination.mask;
  temp2 = (__u32)(pow(2,32)-1) - (__u32)(pow(2,32-das.mask)-1);
  /* Check what forwarding table entries this address range can match */
  for(i = 0;i<forwarding_table.length;i++)
    {
      temp1 = (__u32)(pow(2,32)-1) - (__u32)(pow(2,32-forwarding_table.entries[i].destination.mask)-1);
      if (das.mask == forwarding_table.entries[i].destination.mask)
	{
	  if ((das.address & temp2) == (ntohl(forwarding_table.entries[i].destination.address) & temp1))
	    {
	      /* exact match check if we need to forward it */
	      if (forwarding_table.entries[i].nexthop == -1)
		{
		  /* We are last hop */
		  return;
		}
	      else
		{
		  /* We need to forward but exact match is found */
		  das.address = htonl(das.address);
		  result.set[result.length++] = das;
		  break;
		}
	    }
	  else
	    continue;
	}
      else if (das.mask > forwarding_table.entries[i].destination.mask)
	{
	  if (((das.address & temp1) == (ntohl(forwarding_table.entries[i].destination.address) & temp1)) 
	    && (superset.length == 0 || superset.set[0].mask < forwarding_table.entries[i].destination.mask))
	    {
	      /* we found superset that is smaller than the existing one */
	      superset.set[0] = forwarding_table.entries[i].destination;
	      superset.length = 1;
	    }
	  else 
	    continue;
	}
      else /* das.mask < forwarding_table.entries[i].destination.mask */
	{
	  if ((das.address & temp2) == (ntohl(forwarding_table.entries[i].destination.address) & temp2)) 
	    {
	      /* Found a subset of address range */
	      subset.set[subset.length++] = forwarding_table.entries[i].destination;
	    }
	  else
	    continue;
	}	
    }
  /* Exact match exists? */
  if (result.length > 0)
    modify_and_send_SAVE_update(&result,su);
  /* Only superset exists? */
  else if(superset.length > 0 && subset.length == 0)
    modify_and_send_SAVE_update(&superset,su);
  /* Superset and subset exist */
  else if (subset.length > 0)
    {
      /* check if some prefixes in subset can be combined into larger ones
	 and also if they can all be combined so to exactly cover destination space */
      for(i=0;i<33;i++)
	{
	ss[i].length = 0;
	ss[i].set = malloc(subset.length * sizeof(prefix));
	}
      /* divide them into sets based on their mask length */
      for (i=0;i<subset.length;i++)
	ss[subset.set[i].mask].set[ss[subset.set[i].mask].length++] = subset.set[i];
      /* tyr to recombine addresses in each set so to shrink it */
      for(i=32;i>=0;i--)
	{
	  if(ss[i].length == 0)
	    continue;
	  ra.address = 0;
	  ra = shrink_set(&ss[i]);
	  if(ra.address != 0)
	    ss[i-1].set[ss[i-1].length++] = ra;
	}  
      /* See if we have totally covered destination range or uperset needs to be used also */
      exact = 0;
      for (i=0;i<33;i++)
	{
	  if (ss[i].length == 1)
	    {
	      if (ss[i].set[0].mask == das.mask)
		{
		  if ((ntohl(ss[i].set[0].address) & temp2) == (das.address & temp2))
		  { 
		    exact = 1;
		    break;
		  }
		}
	      else
		break;
	    }
	}
      /* maybe we should check for duplicates in subset set,
	 this is left for future implementation */
      if (exact)
	{
	  /* handle all left subsets */
	  for(i=0;i<subset.length;i++)
	      result.set[result.length++] = subset.set[i]; 
	  modify_and_send_SAVE_update(&result,su);
	}
      else
	{
	  /* handle all left subsets + superset */
	  for(i=0;i<subset.length;i++)
	      result.set[result.length++] = subset.set[i]; 
	  result.set[result.length++] = superset.set[0];
 	  modify_and_send_SAVE_update(&result,su);
	}
    }
}

/****************************************************************
 * receive_SAVE_update                                          *
 *      Accepts and processes SAVE update	                *
 *      Function listens to a netlink socket and,               *
 *      once packet is delivered from kernel queue,             *
 *      processes it, updates SAVE tree and table               *
 *      and, if needed, re-injects packet into network          *
 *      input: void                                             *
 *      output: void                                            *
 ****************************************************************/
void receive_SAVE_update(unsigned char** update, int len)
{
  struct iphdr* header;
  int i, j, k,  tlen, int_len;
  SAVE_update su;
  struct in_addr sinadr, dinadr, ina;
  char source[50],dest[50];
  unsigned char interface[50];
  __u32 ipaddress;

  /* This just obtains addresses of source and destination
     They should be printed somewhere if debugging is desired */
  header = (struct iphdr*)(*update);
  sinadr.s_addr=header->saddr;
  dinadr.s_addr=header->daddr;
  strcpy(source, inet_ntoa(sinadr));
  strcpy(dest, inet_ntoa(dinadr));
  
  /* Take out SAVE_update from string representation 
     This could be taken into string_to_SU function. */
  tlen = 20;
  su.SAVE_version = (unsigned char) (*update)[tlen++];
  su.seqnum = 0;
  for(i=tlen;i<tlen+4;i++)
      su.seqnum = su.seqnum*256 + (int) (*update)[i];
  tlen+=4;
  su.destination.address = 0;
  for(i=tlen;i<tlen+4;i++)
      su.destination.address = su.destination.address*256 + (int) (*update)[i];
  tlen+=4;
  su.destination.mask = (char) (*update)[tlen++];
  su.asv.length = (int)(*update)[tlen++];
  su.asv.vector = malloc(su.asv.length*sizeof(address_set));
  for (i=0;i<su.asv.length;i++)
    {
      su.asv.vector[i].length = (int)(*update)[tlen++];
      su.asv.vector[i].set = malloc(su.asv.vector[i].length*sizeof(prefix));
      for (j=0;j<su.asv.vector[i].length;j++)
	{
	  su.asv.vector[i].set[j].address = 0;
	  for(k=tlen;k<tlen+4;k++)
	    su.asv.vector[i].set[j].address =  su.asv.vector[i].set[j].address*256 + (int) (*update)[k];
	  tlen+=4;
	  su.asv.vector[i].set[j].address = htonl(su.asv.vector[i].set[j].address);
	  su.asv.vector[i].set[j].mask = (char) (*update)[tlen++];
	}
    }
  su.appendable = (unsigned char) (*update)[tlen++];
  int_len = 0;
  
  /* Take out incoming interface for packet. This will be MAC interface */
  for(;tlen<len;tlen++)
    interface[int_len++] = (unsigned char) (*update)[tlen];

  /* Find corresponding IP address */
  ipaddress = find_IP_address(interface, int_len);
  ina.s_addr = ipaddress;
  su.interface = ipaddress;

  /* Adjust incoming tree and table */
  adjust_tree_and_table(&su);

  /* Forward update further */
  forward_SAVE_update(&su);
}

/****************************************************************
 * create_SAVE_update                                           *
 *      Creates SAVE_update for one forwarding table entry	*
 *      input: index of entry in ftable, ptr to address of      *
 *             output string that should hold the update, ptr   *
 *             to length of output string                       *
 *      output: void                                            *
 ****************************************************************/
void create_SAVE_update(int index, unsigned char** save_update, int* len)
{
  int i;
  SAVE_update* su = malloc(sizeof(SAVE_update));
  
  /* Fill in fields of SAVE update */
  su->SAVE_version =  (unsigned char) SAVE_VERSION;
  su->destination.address = forwarding_table.entries[index].destination.address;
  su->destination.mask = forwarding_table.entries[index].destination.mask;
  su->seqnum = forwarding_table.entries[index].seqnum++;
  su->appendable = (char)1;
  su->asv.length = 1;
  su->asv.vector = malloc(sizeof(address_set));
  su->asv.vector[0].length = SAS.length;
  su->asv.vector[0].set = malloc( SAS.length * sizeof(prefix));
  for (i=0;i<SAS.length;i++)
    su->asv.vector[0].set[i] = SAS.set[i];

  /* priority left for later implementation */
  SU_to_string(su,save_update,len);
}

/****************************************************************
 * send_SAVE_update                                             *
 *      Creates and sends SAVE update for specified             *
 *      forwarding table entry	                                *
 *      input: index of entry in ftable                         *
 *      output: void                                            *
 ****************************************************************/
void send_SAVE_update(int index)
{
  int sockfd, i;  
  struct hostent *he;
  struct sockaddr_in their_addr; 	
  char* temp;
  char name[100];
  struct iphdr* header;
  unsigned char* su;
  int len;

  /* Set up a RAW socket */
  if ((sockfd = socket(AF_INET, SOCK_RAW, SAVE_PROTO)) == -1) 
  {
    perror("socket");
    exit(1);
  }
	
  /* intialize IP header fields */
  their_addr.sin_family = AF_INET;   
  their_addr.sin_addr.s_addr = get_random_address(forwarding_table.entries[index].destination);
  bzero(&(their_addr.sin_zero), 8);     	

  temp = malloc(80);
  header = (struct iphdr*) temp;
  header->protocol = 200;

  /* create SAVE update for given forwarding entry */
  create_SAVE_update(index, &su, &len);

  /* Record sending time and change state to DONE */
  forwarding_table.entries[index].entry_state = DONE;
  forwarding_table.entries[index].timestamp = time(NULL); 


  if (sendto(sockfd, su, len, 0, (struct sockaddr*)(&their_addr),sizeof(struct sockaddr)) == -1)
  {       
    perror("send");
    close(sockfd);
    exit(0);
  }

  close(sockfd);
}

/****************************************************************
 * generate_SAVE_update                                         *
 *      Periodically reads forwarding table and                 * 
 *      generates SAVE updates                                  *
 *      input: void                                             *
 *      output: void                                            *
 ****************************************************************/
void generate_SAVE_update()
{
  int i;
  struct in_addr dina, nina;
  char daddr[50], naddr[50];

  while(1)
    {
      /* Examine each entry to see if SAVE_update needs to be generated */
      for (i=0;i<forwarding_table.length;i++)
	{
 	  if ( forwarding_table.entries[i].nexthop!=-1 && 
	       (time(NULL) - forwarding_table.entries[i].timestamp >= BROADCAST_PERIOD 
		||  forwarding_table.entries[i].entry_state == TODO))
	    {
	      dina.s_addr = forwarding_table.entries[i].destination.address;
	      nina.s_addr = forwarding_table.entries[i].nexthop;
	      strcpy(daddr,inet_ntoa(dina));
	      strcpy(naddr,inet_ntoa(nina));
	      if (forwarding_table.entries[i].destination.address == 0 ) 
		{
		  /* add here default address handling */
		  continue; 
		}
	      send_SAVE_update(i);
	    }
	}
      /* This is how long to wait before checking again. Currently it is 1 sec */
      sleep(1);
    }
}

/****************************************************************
 * Main program                                                 *
 *      Creates threads to generate and handle SAVE packets	*
 ****************************************************************/

int main()
{
  pthread_t thread[4]; 

  initialize_ftable();
  initialize_SAS();
  initialize_interfaces();
  initialize_itree();

  pthread_create(&thread[0], NULL, (void*)monitor_queue, &thread_id[0]); 
  pthread_create(&thread[1], NULL, (void*)generate_SAVE_update, &thread_id[1]);
  pthread_create(&thread[2], NULL, (void*)monitor_fwtable, &thread_id[2]);       
  pthread_create(&thread[3], NULL, (void*)server_start, &thread_id[3]); 	 

  pthread_join(thread[0], NULL);   
  pthread_join(thread[1], NULL); 
  pthread_join(thread[2], NULL); 

  return 0;
}


















