/* File that contains functions used for listening at 
   Linux netlink socket and thus monitoring forwarding 
   table changes */

#ifndef __FTABLE_MONITOR_H
#define __FTABLE_MONITOR_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <syslog.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string.h>
#include <stdio.h>  
#include <arpa/inet.h>
#include <time.h>
#include <netinet/ip.h>
#include <sys/ioctl.h>
#include <linux/in_route.h>
#include <linux/sockios.h>
#include <fnmatch.h>

#include "rt_names.h"
#include "utils.h"
#include "libnetlink.h"
#include "ll_map.h"

/* Netlink message */
struct nlmsg_list
{
	struct nlmsg_list *next;
	struct nlmsghdr	  h;
};

static int rtnl_rtcache_request(struct rtnl_handle *rth, int family);
int print_route(struct sockaddr_nl *who, struct nlmsghdr *n, void* arg);
void ipaddr_reset_filter(int oneline);
static int iproute_list(char** result);
static int accept_msg(struct sockaddr_nl *who, struct nlmsghdr *n, void* arg);
char* get_fwtable(void);
void monitor_fwtable(void);

#endif



