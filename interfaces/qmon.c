#include "qmon.h"
#include "save.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <linux/ip.h>


/*********************************************
 * die                                       *
 *      Destroys ipq handle in case of error * 
 *      input: struct ipq_handle             * 
 *      output: void                         * 
 *********************************************/
static void die(struct ipq_handle *h)
{
  ipq_perror("passer");
  ipq_destroy_handle(h);
  exit(1);
}

/*********************************************
 * monitor_queue                             *
 *      Monitors Netlink queue and delivers  *
 *      captured packets to the SAVE app.    *
 *      So far only SAVE updates are captured*
 *      but this is a way to filter using    *
 *      incoming table.                      *
 *      input: void                          * 
 *      output: void                         * 
 *********************************************/
void monitor_queue()
{
  int status, i;
  struct iphdr* header;
  struct in_addr sinadr, dinadr;
  char source[50],dest[50];
  unsigned char buf[BUFSIZE];
  unsigned char* temp;
  struct ipq_handle *h;
  h = ipq_create_handle(0);
  if (!h)
    die(h);
  status = ipq_set_mode(h, IPQ_COPY_PACKET, BUFSIZE);
  if (status < 0)
    die(h);
  
  /* Infinite loop in which we wait for packets from the queue */
  do{
    status = ipq_read(h, buf, BUFSIZE, 0);
    if (status < 0)
      die(h);
    switch (ipq_message_type(buf)) {
    case NLMSG_ERROR:
      fprintf(stderr, "Received error message %d\n",
	      ipq_get_msgerr(buf));
      break;
      
    case IPQM_PACKET: {
      ipq_packet_msg_t *m = ipq_get_packet(buf);
      temp = (unsigned char*) malloc(m->data_len + m->hw_addrlen + 1);
      /* Copy payload and hardware address of incoming interface to a string and
	 call SAVE function to processs received update. Were we to capture
	 packets other than SAVE updates, here we should differentiate which function to call based on protocol
	 number in IP header. SAVE's number is 200 */
      for (i=0;i<m->data_len;i++)
	temp[i]=(unsigned char) m->payload[i];
      for (;i<m->data_len + (int)m->hw_addrlen;i++)
	temp[i]=(unsigned char) m->hw_addr[i-m->data_len];
      receive_SAVE_update(&temp,i);
      /* If we decided to let packet flow we would do:
      status = ipq_set_verdict(h, m->packet_id, NF_ACCEPT, 0, NULL);
      currently it is consumed by us
      */
      break;
    }
    
    default:
      fprintf(stderr, "Unknown message type!\n");
      break;
    }
  } while (1);
  
  ipq_destroy_handle(h);
}
