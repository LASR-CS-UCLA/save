/*  This was modified from rtmon.c and ipmonitor.c from iproute2 suite
    <ftp://ftp.inr.ac.ru/ip-routing/> by Alexey Kuznetsov, <kuznet@ms2.inr.ac.ru> */

#include "fwtable_monitor.h"
#include "ftable.h"

int resolve_hosts = 0;
static int init_phase = 1;
int show_stats = 0;
char * _SL_ = NULL;
int preferred_family = AF_NETLINK;
int oneline = 0;

/* Structure needed to communicate request to Netlink socket 
   and retrieve result */
static struct
{
	int tb;
	int flushed;
	char *flushb;
	int flushp;
	int flushe;
	struct rtnl_handle *rth;
	int protocol, protocolmask;
	int scope, scopemask;
	int type, typemask;
	int tos, tosmask;
	int iif, iifmask;
	int oif, oifmask;
	int realm, realmmask;
	inet_prefix rprefsrc;
	inet_prefix rvia;
	inet_prefix rdst;
	inet_prefix mdst;
	inet_prefix rsrc;
	inet_prefix msrc;
	int ifindex;
	int family;
	int oneline;
	int showqueue;
	inet_prefix pfx;
	int flags, flagmask;
	int up;
	char *label;
} filter;

/* These are unmodified from rtmon.c */
static int flush_update(void)
{
	if (rtnl_send(filter.rth, filter.flushb, filter.flushp) < 0) {
		perror("Failed to send flush request\n");
		return -1;
	}
	filter.flushp = 0;
	return 0;
}

void iproute_reset_filter(void)
{
	memset(&filter, 0, sizeof(filter));
	filter.mdst.bitlen = -1;
	filter.msrc.bitlen = -1;
}


static int rtnl_rtcache_request(struct rtnl_handle *rth, int family)
{
	struct {
		struct nlmsghdr nlh;
		struct rtmsg rtm;
	} req;
	struct sockaddr_nl nladdr;

	memset(&nladdr, 0, sizeof(nladdr));
	memset(&req, 0, sizeof(req));
	nladdr.nl_family = AF_NETLINK;

	req.nlh.nlmsg_len = sizeof(req);
	req.nlh.nlmsg_type = RTM_GETROUTE;
	req.nlh.nlmsg_flags = NLM_F_ROOT|NLM_F_REQUEST;
	req.nlh.nlmsg_pid = 0;
	req.nlh.nlmsg_seq = rth->dump = ++rth->seq;
	req.rtm.rtm_family = family;
	req.rtm.rtm_flags |= RTM_F_CLONED;

	return sendto(rth->fd, (void*)&req, sizeof(req), 0, (struct sockaddr*)&nladdr, sizeof(nladdr));
}

/*********************************************
 * print_route                               *
 *     Lists a route in Kernel routing       *
 *     table and returns it in a string      *
 *     Format of string is described in      *
 *     list_routes, this function appends a  *
 *     single entry to that string           *
 *     input: address of netlink socket,     *
 *            Netlink message header and     *
 *            pointer to string that should  *
 *	      hold the result                *
 *     output: int                           *
 *********************************************/
int print_route(struct sockaddr_nl *who, struct nlmsghdr *n, void* arg)
{
	struct rtmsg *r = NLMSG_DATA(n);
	int len = n->nlmsg_len;
	struct rtattr * tb[RTA_MAX+1];
	char abuf[256];
	char daddr[256];
	char nexthop[256];
	unsigned int mask;
	char device[256];
	inet_prefix dst;
	inet_prefix src;
	inet_prefix prefsrc;
	inet_prefix via;
	int host_len = -1;
	int deleted = 0;
	char* result;
	unsigned int* array_address = (unsigned int*) &result;

	int offset;

	SPRINT_BUF(b1);

	strcpy(nexthop,"");
	strcpy(device,"");

	/* Many special cases that SAVE does not handle */
	if (n->nlmsg_type != RTM_NEWROUTE && n->nlmsg_type != RTM_DELROUTE) 
	  {
	    fprintf(stderr, "Not a route: %08x %08x %08x\n",
		    n->nlmsg_len, n->nlmsg_type, n->nlmsg_flags);
	    return 0;
	  }
	
	if (filter.flushb && n->nlmsg_type != RTM_NEWROUTE)
	  return 0;
	len -= NLMSG_LENGTH(sizeof(*r));
	if (len < 0) 
	  {
	    fprintf(stderr, "BUG: wrong nlmsg len %d\n", len);
	    return -1;
	  }
	
	if (r->rtm_family == AF_INET6)
	  host_len = 128;
	else if (r->rtm_family == AF_INET)
	  host_len = 32;
	else if (r->rtm_family == AF_DECnet)
	  host_len = 16;
	else if (r->rtm_family == AF_IPX)
	  host_len = 80;
	
	if (r->rtm_family == AF_INET6) 
	  {
	    if (filter.tb) 
	      {
		if (filter.tb < 0) 
		  {
		    if (!(r->rtm_flags&RTM_F_CLONED))
		      return 0;
		  } 
		else 
		  {
		    if (r->rtm_flags&RTM_F_CLONED)
		      return 0;
		    if (filter.tb == RT_TABLE_LOCAL) 
		      {
			if (r->rtm_type != RTN_LOCAL)
			  return 0;
		      } else if (filter.tb == RT_TABLE_MAIN) 
			{
			  if (r->rtm_type == RTN_LOCAL)
			    return 0;
			} 
		    else 
		      {
			return 0;
		      }
		  }
	      }
	  } 
	else 
	  {
	    if (filter.tb > 0 && filter.tb != r->rtm_table)
	      {
		return 0;
	      }
	  }

	if ((filter.protocol^r->rtm_protocol)&filter.protocolmask)
	  return 0;
	if ((filter.scope^r->rtm_scope)&filter.scopemask)
	  return 0;
	if ((filter.type^r->rtm_type)&filter.typemask)
	  return 0;
	if ((filter.tos^r->rtm_tos)&filter.tosmask)
	  return 0;
	if (filter.rdst.family &&
	    (r->rtm_family != filter.rdst.family || filter.rdst.bitlen > r->rtm_dst_len))
	  return 0;
	if (filter.mdst.family &&
	    (r->rtm_family != filter.mdst.family ||
	     (filter.mdst.bitlen >= 0 && filter.mdst.bitlen < r->rtm_dst_len)))
	  return 0;
	if (filter.rsrc.family &&
	    (r->rtm_family != filter.rsrc.family || filter.rsrc.bitlen > r->rtm_src_len))
	  return 0;
	if (filter.msrc.family &&
	    (r->rtm_family != filter.msrc.family ||
	     (filter.msrc.bitlen >= 0 && filter.msrc.bitlen < r->rtm_src_len)))
	  return 0;
	if (filter.rvia.family && r->rtm_family != filter.rvia.family)
	  return 0;
	if (filter.rprefsrc.family && r->rtm_family != filter.rprefsrc.family)
	  return 0;
	
	memset(tb, 0, sizeof(tb));
	parse_rtattr(tb, RTA_MAX, RTM_RTA(r), len);
	
	memset(&dst, 0, sizeof(dst));
	dst.family = r->rtm_family;
	
	if (tb[RTA_DST])
	  memcpy(&dst.data, RTA_DATA(tb[RTA_DST]), (r->rtm_dst_len+7)/8);
	if (filter.rsrc.family || filter.msrc.family) 
	  {
	    memset(&src, 0, sizeof(src));
	    src.family = r->rtm_family;
	    if (tb[RTA_SRC])
	      memcpy(&src.data, RTA_DATA(tb[RTA_SRC]), (r->rtm_src_len+7)/8);
	  }
	if (filter.rvia.bitlen>0) 
	  {
	    memset(&via, 0, sizeof(via));
	    via.family = r->rtm_family;
	    if (tb[RTA_GATEWAY])
	      memcpy(&via.data, RTA_DATA(tb[RTA_GATEWAY]), host_len);
	  }
	if (filter.rprefsrc.bitlen>0) 
	  {
	    memset(&prefsrc, 0, sizeof(prefsrc));
	    prefsrc.family = r->rtm_family;
	    if (tb[RTA_PREFSRC])
	      memcpy(&prefsrc.data, RTA_DATA(tb[RTA_PREFSRC]), host_len);
	  }

	if (filter.rdst.family && inet_addr_match(&dst, &filter.rdst, filter.rdst.bitlen))
	  return 0;
	if (filter.mdst.family && filter.mdst.bitlen >= 0 &&
	    inet_addr_match(&dst, &filter.mdst, r->rtm_dst_len))
	  return 0;
	
	if (filter.rsrc.family && inet_addr_match(&src, &filter.rsrc, filter.rsrc.bitlen))
	  return 0;
	if (filter.msrc.family && filter.msrc.bitlen >= 0 &&
	    inet_addr_match(&src, &filter.msrc, r->rtm_src_len))
	  return 0;
	
	if (filter.rvia.family && inet_addr_match(&via, &filter.rvia, filter.rvia.bitlen))
	  return 0;
	if (filter.rprefsrc.family && inet_addr_match(&prefsrc, &filter.rprefsrc, filter.rprefsrc.bitlen))
	  return 0;
	if (filter.realmmask) 
	  {
	    __u32 realms = 0;
	    if (tb[RTA_FLOW])
	      realms = *(__u32*)RTA_DATA(tb[RTA_FLOW]);
	    if ((realms^filter.realm)&filter.realmmask)
	      return 0;
	  }
	
	if (filter.iifmask) 
	  {
	    int iif = 0;
	    if (tb[RTA_IIF])
	      iif = *(int*)RTA_DATA(tb[RTA_IIF]);
	    if ((iif^filter.iif)&filter.iifmask)
	      return 0;
	  }
	if (filter.oifmask) 
	  {
	    int oif = 0;
	    if (tb[RTA_OIF])
	      oif = *(int*)RTA_DATA(tb[RTA_OIF]);
	    if ((oif^filter.oif)&filter.oifmask)
	      return 0;
	}
	if (filter.flushb && 
	    r->rtm_family == AF_INET6 &&
	    r->rtm_dst_len == 0 &&
	    r->rtm_type == RTN_UNREACHABLE &&
	    tb[RTA_PRIORITY] &&
	    *(int*)RTA_DATA(tb[RTA_PRIORITY]) == -1)
	  return 0;
	
	if (filter.flushb) 
	  {
	    struct nlmsghdr *fn;
	    if (NLMSG_ALIGN(filter.flushp) + n->nlmsg_len > filter.flushe) 
	      {
		if (flush_update())
		  return -1;
	      }
	    fn = (struct nlmsghdr*)(filter.flushb + NLMSG_ALIGN(filter.flushp));
	    memcpy(fn, n, n->nlmsg_len);
	    fn->nlmsg_type = RTM_DELROUTE;
	    fn->nlmsg_flags = NLM_F_REQUEST;
	    fn->nlmsg_seq = ++filter.rth->seq;
	    filter.flushp = (((char*)fn) + n->nlmsg_len) - filter.flushb;
	    filter.flushed++;
	    if (show_stats < 2)
	      return 0;
	  }

	/* Here we actually get data about the route */
	/* Is it deleted */
	if (n->nlmsg_type == RTM_DELROUTE)
	  deleted = 1;
	/* Get destination address and mask */
	if (r->rtm_type != RTN_UNICAST && !filter.type)
	  strcpy(daddr, rtnl_rtntype_n2a(r->rtm_type, b1, sizeof(b1)));
	if (tb[RTA_DST]) {
		if (r->rtm_dst_len != host_len) {
		  strcpy(daddr, rt_addr_n2a(r->rtm_family, RTA_PAYLOAD(tb[RTA_DST]),RTA_DATA(tb[RTA_DST]), abuf, sizeof(abuf)));
		  mask = r->rtm_dst_len;
		} else {
		  strcpy(daddr, rt_addr_n2a(r->rtm_family, RTA_PAYLOAD(tb[RTA_DST]),RTA_DATA(tb[RTA_DST]), abuf, sizeof(abuf)));
		  mask = 32;
		}
	} else if (r->rtm_dst_len) {
		 strcpy(daddr, "0");
		 mask = r->rtm_dst_len;
	} else {
		 strcpy(daddr, "default");
		 mask = 0;
	}
	/* Here we could get the source that we learnt the route from */
	if (tb[RTA_SRC]) {
		if (r->rtm_src_len != host_len) {
		  //fprintf(fp, "from %s/%u ", rt_addr_n2a(r->rtm_family,
		  //RTA_PAYLOAD(tb[RTA_SRC]),
		  //RTA_DATA(tb[RTA_SRC]),
		  //abuf, sizeof(abuf)),
		  //r->rtm_src_len
		  //);
		} else {
		  //fprintf(fp, "from %s ", format_host(r->rtm_family,
		  //			       RTA_PAYLOAD(tb[RTA_SRC]),
		  //			       RTA_DATA(tb[RTA_SRC]),
		  //			       abuf, sizeof(abuf))
		  //	);
		}
	} else if (r->rtm_src_len) {
	  //fprintf(fp, "from 0/%u ", r->rtm_src_len);
	}
	/* Here we could get TOS values for the route */
	if (r->rtm_tos && filter.tosmask != -1) {
	  //SPRINT_BUF(b1);
	  //fprintf(fp, "tos %s ", rtnl_dsfield_n2a(r->rtm_tos, b1, sizeof(b1)));
	}
	/* Get nexthop */
	if (tb[RTA_GATEWAY] && filter.rvia.bitlen != host_len) {
	  strcpy(nexthop,format_host(r->rtm_family,
				    RTA_PAYLOAD(tb[RTA_GATEWAY]),
				    RTA_DATA(tb[RTA_GATEWAY]),
				    abuf, sizeof(abuf)));
	}

	/* Get output interface */
	if (tb[RTA_OIF] && filter.oifmask != -1)
	  strcpy(device, ll_index_to_name(*(int*)RTA_DATA(tb[RTA_OIF])));

	/* Here we could get some other useful info about the route */
	if (!(r->rtm_flags&RTM_F_CLONED)) {
	  //if (r->rtm_table != RT_TABLE_MAIN && !filter.tb)
	  //	fprintf(fp, " table %s ", rtnl_rttable_n2a(r->rtm_table, b1, sizeof(b1)));
	  //if (r->rtm_protocol != RTPROT_BOOT && filter.protocolmask != -1)
	  //	fprintf(fp, " proto %s ", rtnl_rtprot_n2a(r->rtm_protocol, b1, sizeof(b1)));
	  //if (r->rtm_scope != RT_SCOPE_UNIVERSE && filter.scopemask != -1)
	  //	fprintf(fp, " scope %s ", rtnl_rtscope_n2a(r->rtm_scope, b1, sizeof(b1)));
	}
	if (tb[RTA_PREFSRC] && filter.rprefsrc.bitlen != host_len) {
	  /* Do not use format_host(). It is our local addr
	     and symbolic name will not be useful.
	  */
	  //fprintf(fp, " src %s ", 
	  //	rt_addr_n2a(r->rtm_family,
	  //		    RTA_PAYLOAD(tb[RTA_PREFSRC]),
	  //		    RTA_DATA(tb[RTA_PREFSRC]),
	  //		    abuf, sizeof(abuf)));
	}
	//if (tb[RTA_PRIORITY])
	//fprintf(fp, " metric %d ", *(__u32*)RTA_DATA(tb[RTA_PRIORITY]));
	//if (r->rtm_flags & RTNH_F_DEAD)
	//fprintf(fp, "dead ");
	//if (r->rtm_flags & RTNH_F_ONLINK)
	//fprintf(fp, "onlink ");
	//if (r->rtm_flags & RTNH_F_PERVASIVE)
	//fprintf(fp, "pervasive ");
	//if (r->rtm_flags & RTM_F_EQUALIZE)
	//fprintf(fp, "equalize ");
	//if (r->rtm_flags & RTM_F_NOTIFY)
	//fprintf(fp, "notify ");
	
	if (tb[RTA_FLOW] && filter.realmmask != ~0U) {
	  __u32 to = *(__u32*)RTA_DATA(tb[RTA_FLOW]);
	  __u32 from = to>>16;
	  to &= 0xFFFF;
	  //fprintf(fp, "realm%s ", from ? "s" : "");
	  if (from) {
	    //fprintf(fp, "%s/",
	    //	rtnl_rtrealm_n2a(from, b1, sizeof(b1)));
	  }
	  //	fprintf(fp, "%s ",
	  //rtnl_rtrealm_n2a(to, b1, sizeof(b1)));
	}
	if ((r->rtm_flags&RTM_F_CLONED) && r->rtm_family == AF_INET) {
	  //__u32 flags = r->rtm_flags&~0xFFFF;
	  //int first = 1;
	  //fprintf(fp, "%s    cache ", _SL_);

#define PRTFL(fl,flname) if (flags&RTCF_##fl) { \
  flags &= ~RTCF_##fl; \
  fprintf(fp, "%s" flname "%s", first ? "<" : "", flags ? "," : "> "); \
  first = 0; }
	  //PRTFL(LOCAL, "local");
	  //PRTFL(REJECT, "reject");
	  //PRTFL(MULTICAST, "mc");
	  //PRTFL(BROADCAST, "brd");
	  //PRTFL(DNAT, "dst-nat");
	  //PRTFL(SNAT, "src-nat");
	  //PRTFL(MASQ, "masq");
	  //PRTFL(DIRECTDST, "dst-direct");
	  //PRTFL(DIRECTSRC, "src-direct");
	  //PRTFL(REDIRECTED, "redirected");
	  //PRTFL(DOREDIRECT, "redirect");
	  //PRTFL(FAST, "fastroute");
	  //PRTFL(NOTIFY, "notify");
	  //PRTFL(TPROXY, "proxy");
#ifdef RTCF_EQUALIZE
	  //PRTFL(EQUALIZE, "equalize");
#endif
	  //if (flags)
	  //fprintf(fp, "%s%x> ", first ? "<" : "", flags);
	  if (tb[RTA_CACHEINFO]) {
	    //struct rta_cacheinfo *ci = RTA_DATA(tb[RTA_CACHEINFO]);
	    static int hz;
	    if (!hz)
	      hz = get_hz();
	    //if (ci->rta_expires != 0)
				//fprintf(fp, " expires %dsec", ci->rta_expires/hz);
	    //if (ci->rta_error != 0)
				//fprintf(fp, " error %d", ci->rta_error);
	    if (show_stats) {
				//if (ci->rta_clntref)
	      //fprintf(fp, " users %d", ci->rta_clntref);
				//if (ci->rta_used != 0)
	      //fprintf(fp, " used %d", ci->rta_used);
				//if (ci->rta_lastuse != 0)
	      //fprintf(fp, " age %dsec", ci->rta_lastuse/hz);
	    }
#ifdef RTNETLINK_HAVE_PEERINFO
	    //if (ci->rta_id)
				//fprintf(fp, " ipid 0x%04x", ci->rta_id);
	    //if (ci->rta_ts || ci->rta_tsage)
				//fprintf(fp, " ts 0x%x tsage %dsec", ci->rta_ts, ci->rta_tsage);
#endif
	  }
	} else if (r->rtm_family == AF_INET6) {
	  struct rta_cacheinfo *ci = NULL;
	  if (tb[RTA_CACHEINFO])
	    ci = RTA_DATA(tb[RTA_CACHEINFO]);
	  if ((r->rtm_flags & RTM_F_CLONED) || (ci && ci->rta_expires)) {
	    static int hz;
	    if (!hz)
	      hz = get_hz();
	    //if (r->rtm_flags & RTM_F_CLONED)
				//fprintf(fp, "%s    cache ", _SL_);
	    //if (ci->rta_expires)
				//fprintf(fp, " expires %dsec", ci->rta_expires/hz);
	    //if (ci->rta_error != 0)
				//fprintf(fp, " error %d", ci->rta_error);
	    if (show_stats) {
				//if (ci->rta_clntref)
	      //fprintf(fp, " users %d", ci->rta_clntref);
				//if (ci->rta_used != 0)
	      //fprintf(fp, " used %d", ci->rta_used);
				//if (ci->rta_lastuse != 0)
	      //fprintf(fp, " age %dsec", ci->rta_lastuse/hz);
	    }
	  } else if (ci) {
	    //if (ci->rta_error != 0)
	    //	fprintf(fp, " error %d", ci->rta_error);
	  }
	}
	if (tb[RTA_METRICS]) {
	  int i;
	  unsigned mxlock = 0;
	  struct rtattr *mxrta[RTAX_MAX+1];
	  
		memset(mxrta, 0, sizeof(mxrta));
		
		parse_rtattr(mxrta, RTAX_MAX, RTA_DATA(tb[RTA_METRICS]),
			     RTA_PAYLOAD(tb[RTA_METRICS]));
		if (mxrta[RTAX_LOCK])
		  mxlock = *(unsigned*)RTA_DATA(mxrta[RTAX_LOCK]);
		
		for (i=2; i<=RTAX_MAX; i++) {
		  //static char *mx_names[] = 
		  //{
		  //	"mtu",
		  //	"window",
		  //	"rtt",
		  //	"rttvar",
		  //	"ssthresh",
		  //	"cwnd",
		  //	"advmss",
		  //	"reordering",
		  //};
		  static int hz;
		  if (mxrta[i] == NULL)
		    continue;
		  if (!hz)
		    hz = get_hz();
		  //if (i-2 < sizeof(mx_names)/sizeof(char*))
				//fprintf(fp, " %s", mx_names[i-2]);
		  //else
				//fprintf(fp, " metric%d", i);
		  //if (mxlock & (1<<i))
				//fprintf(fp, " lock");
		  
			//if (i != RTAX_RTT && i != RTAX_RTTVAR)
				//fprintf(fp, " %u", *(unsigned*)RTA_DATA(mxrta[i]));
		  else {
		    unsigned val = *(unsigned*)RTA_DATA(mxrta[i]);
		    
		    val *= 1000;
				if (i == RTAX_RTT)
				  val /= 8;
				else
				  val /= 4;
				//if (val >= hz)
				//fprintf(fp, " %ums", val/hz);
				//else
				//fprintf(fp, " %.2fms", (float)val/hz);
		  }
		}
	}
	if (tb[RTA_IIF] && filter.iifmask != -1) {
	  //fprintf(fp, " iif %s", ll_index_to_name(*(int*)RTA_DATA(tb[RTA_IIF])));
	}
	/* Multipath route */
	if (tb[RTA_MULTIPATH]) {
	  struct rtnexthop *nh = RTA_DATA(tb[RTA_MULTIPATH]);
	  //int first = 0;

	  len = RTA_PAYLOAD(tb[RTA_MULTIPATH]);
	  
	  for (;;) {
	    if (len < sizeof(*nh))
	      break;
	    if (nh->rtnh_len > len)
	      break;
	    if (r->rtm_flags&RTM_F_CLONED && r->rtm_type == RTN_MULTICAST) {
				//if (first)
	      //fprintf(fp, " Oifs:");
				//else
	      //fprintf(fp, " ");
	    } //else
				//fprintf(fp, "%s\tnexthop", _SL_);
	    if (nh->rtnh_len > sizeof(*nh)) {
	      memset(tb, 0, sizeof(tb));
	      parse_rtattr(tb, RTA_MAX, RTNH_DATA(nh), nh->rtnh_len - sizeof(*nh));
	      if (tb[RTA_GATEWAY]) {
		strcpy(nexthop, format_host(r->rtm_family,
					    RTA_PAYLOAD(tb[RTA_GATEWAY]),
					    RTA_DATA(tb[RTA_GATEWAY]),
					    abuf, sizeof(abuf)));
		//fprintf(fp, " via %s ", 
		//format_host(r->rtm_family,
		//RTA_PAYLOAD(tb[RTA_GATEWAY]),
		//RTA_DATA(tb[RTA_GATEWAY]),
		//abuf, sizeof(abuf)));
	      }
	    }
	    if (r->rtm_flags&RTM_F_CLONED && r->rtm_type == RTN_MULTICAST) 
	      {
		//fprintf(fp, " %s", ll_index_to_name(nh->rtnh_ifindex));
		//if (nh->rtnh_hops != 1)
		//fprintf(fp, "(ttl>%d)", nh->rtnh_hops);
	      } 
	    else 
	      {
		//fprintf(fp, " dev %s", ll_index_to_name(nh->rtnh_ifindex));
		//fprintf(fp, " weight %d", nh->rtnh_hops+1);
	      }
	    //if (nh->rtnh_flags & RTNH_F_DEAD)
	    //	fprintf(fp, " dead");
	    //if (nh->rtnh_flags & RTNH_F_ONLINK)
	    //	fprintf(fp, " onlink");
	    //if (nh->rtnh_flags & RTNH_F_PERVASIVE)
	    //	fprintf(fp, " pervasive");
	    len -= NLMSG_ALIGN(nh->rtnh_len);
	    nh = RTNH_NEXT(nh);
	  }
	}
	
	/* Copy all we learnt in result string and return it */
	array_address = (unsigned int*) arg;

	if(*array_address == 0)
	{
	  result = malloc(sizeof(daddr) + sizeof(mask) + sizeof(nexthop) + sizeof(deleted) + 5);
	  array_address= (unsigned int*) &result;
	  offset = 0;
	}
	else 
	  for(offset=0;result[offset]!='|';offset++);

        sprintf((result+offset), "%s %d %s %d;|",daddr, mask, nexthop, deleted);
	*((unsigned int*)arg) = *array_address;
	return 0;
}

/*********************************************
 * list_routes                               *
 *     Lists all routes in Kernel routing    *
 *     table and returns them in a string    *
 *     Format of string is                   *
 *       entries are separated by ;          *
 *       | signifies end of the whole string *
 *       Entries have fields                 *
 *           string dest IP address          *
 *           int mask                        *
 *           string nexthop IP address       *
 *           int deleted (0 - no, 1 - yes)   *
 *       Fields are separated by single space* 
 *     input: address of a string for result *
 *     output: int                           *
 *********************************************/
static int list_routes(char** result)
{
	int do_ipv6 = preferred_family;
	struct rtnl_handle rth;
	char *id = NULL;
	char *od = NULL;
	unsigned int* array_address;

	iproute_reset_filter();
	filter.tb = RT_TABLE_MAIN;

	if (do_ipv6 == AF_UNSPEC && filter.tb)
		do_ipv6 = AF_INET;

	/* Open netlink socket */
	if (rtnl_open(&rth, 0) < 0)
		exit(1);

	/* Get all interfaces */
	ll_init_map(&rth);

	
	if (id || od)  {
		int idx;

		if (id) {
			if ((idx = ll_name_to_index(id)) == 0) {
				fprintf(stderr, "Cannot find device \"%s\"\n", id);
				return -1;
			}
			filter.iif = idx;
			filter.iifmask = -1;
		}
		if (od) {
			if ((idx = ll_name_to_index(od)) == 0) {
				fprintf(stderr, "Cannot find device \"%s\"\n", od);
				return -1;
			}
			filter.oif = idx;
			filter.oifmask = -1;
		}
	}
	/* This is for flushing contents of Kernel routing table
	   Not used for now */
	/*
	if (flush) {
		int round = 0;
		char flushb[4096-512];

		if (filter.tb == -1) {
			if (do_ipv6 != AF_INET6) {
				iproute_flush_cache();
				if (show_stats)
					printf("*** IPv4 routing cache is flushed.\n");
			}
			if (do_ipv6 == AF_INET)
				return 0;
		}

		filter.flushb = flushb;
		filter.flushp = 0;
		filter.flushe = sizeof(flushb);
		filter.rth = &rth;

		for (;;) {
			if (rtnl_wilddump_request(&rth, do_ipv6, RTM_GETROUTE) < 0) {
				perror("Cannot send dump request");
				exit(1);
			}
			filter.flushed = 0;

			if (rtnl_dump_filter(&rth, print_route, (void*) result, NULL, NULL) < 0) {
				fprintf(stderr, "Flush terminated\n");
				exit(1);
			}
			if (filter.flushed == 0) {
				if (round == 0) {
					if (filter.tb != -1 || do_ipv6 == AF_INET6)
						fprintf(stderr, "Nothing to flush.\n");
				} else if (show_stats)
					printf("*** Flush is complete after %d round%s ***\n", round, round>1?"s":"");
				fflush(stdout);
				return 0;
			}
			round++;
			if (flush_update() < 0)
				exit(1);
			if (show_stats) {
				printf("\n*** Round %d, deleting %d entries ***\n", round, filter.flushed);
				fflush(stdout);
			}
		}
	}
	*/
	if (filter.tb != -1) {
		if (rtnl_wilddump_request(&rth, do_ipv6, RTM_GETROUTE) < 0) {
			perror("Cannot send dump request");
			exit(1);
		}
	} else {
		if (rtnl_rtcache_request(&rth, do_ipv6) < 0) {
			perror("Cannot send dump request");
			exit(1);
		}
	}
	*array_address=0;

	/* Here we send request for listing the table */
	if (rtnl_dump_filter(&rth, print_route, (void*) array_address, NULL, NULL) < 0) {
		fprintf(stderr, "Dump terminated\n");
		exit(1);
	} 
	*result=*array_address;
	return 0;
}

/*********************************************
 * accept_msg                                *
 *     Acepts event from Netlink socket and  *
 *     processes it                          *
 *     input: address of netlink socket,     *
 *            Netlink message header and     *
 *            pointer to string that should  *
 *	      hold the result                *
 *     output: int                           *
 *********************************************/
int accept_msg(struct sockaddr_nl *who, struct nlmsghdr *n, void* arg)
{
  char* result;
  unsigned int* array_address = &result;

  /* Message is about route change */
  if (n->nlmsg_type == RTM_NEWROUTE || n->nlmsg_type == RTM_DELROUTE) 
    {
      result = NULL;

      /* Here we take out from the message route info */
      print_route(who, n, array_address);
      result=(char*)(*array_address);
      
      /* And call SAVE function to process it */
      process_ft_update(result);
      fflush(stdout);
      return 0;
  }
  /* Message is about link change */
  if (n->nlmsg_type == RTM_NEWLINK || n->nlmsg_type == RTM_DELLINK) {
    ll_remember_index(who, n, NULL);
    /* Here handle link deletions when interface fails */
    //print_linkinfo(who, n, arg);
    return 0;
  }
  /* Message is about IP address change on one of interfaces */
  if (n->nlmsg_type == RTM_NEWADDR || n->nlmsg_type == RTM_DELADDR) {
    /* Handle this */
    //print_addrinfo(who, n, arg);
    return 0;
  }
  /* Message is about change of neighbor address (neighbor here is 
     on the other side of the link */
  if (n->nlmsg_type == RTM_NEWNEIGH || n->nlmsg_type == RTM_DELNEIGH) {
    //print_neigh(who, n, arg);
    return 0;
  }
  /* Message for timestamp, here we actually don't use this timestamp */
  if (n->nlmsg_type == 15) {
    char *tstr;
    time_t secs = ((__u32*)NLMSG_DATA(n))[0];
    long usecs = ((__u32*)NLMSG_DATA(n))[1];
    tstr = asctime(localtime(&secs));
    tstr[strlen(tstr)-1] = 0;
    return 0;
  }
  if (n->nlmsg_type == RTM_NEWQDISC ||
      n->nlmsg_type == RTM_DELQDISC ||
      n->nlmsg_type == RTM_NEWTCLASS ||
      n->nlmsg_type == RTM_DELTCLASS ||
      n->nlmsg_type == RTM_NEWTFILTER ||
      n->nlmsg_type == RTM_DELTFILTER)
    return 0;
  if (n->nlmsg_type != NLMSG_ERROR && n->nlmsg_type != NLMSG_NOOP &&
      n->nlmsg_type != NLMSG_DONE) {
    /* Here some warning message can be printed */
  }
  return 0;
}

/*********************************************
 * get_fwtable                               *
 *     Reads Kernel routing table            *
 *     and returns it in a string            *
 *     input: void                           *
 *     output: string                        *
 *********************************************/
char* get_fwtable(void)
{
  char* result = NULL;
  filter.family=AF_PACKET;
  list_routes(&result);
  return result;
}

/*********************************************
 * monitor_ftable                            *
 *     Monitors forwarding table through     *
 *     Netlink socket and reports any        *
 *     changes to SAVE module                *
 *     input: void                           *
 *     output: void                          *
 *********************************************/
void monitor_fwtable(void)
{
  struct rtnl_handle rth;
  unsigned groups = ~0U;
  char* result=NULL;
  
  filter.family=AF_PACKET;
  
  /* Open netlink handle */
  if (rtnl_open(&rth, groups) < 0)
    exit(1);
  
  if (rtnl_wilddump_request(&rth, AF_UNSPEC, RTM_GETLINK) < 0) {
    perror("Cannot send dump request");
    exit(1);
  }

  init_phase = 0;
  
  /* Start monitoring, use function accept_msg to handle
     any new event. Result is passed between several calls
     so new data can be concatenated to it - listing of
     forwarding table is actually done through several calls
     to accept_msg */
  if (rtnl_listen(&rth, accept_msg, (void*) &result) < 0)
    exit(2);
}


/* Functions from ipaddr that we didn't really use but might be useful later */
/*

int store_nlmsg(struct sockaddr_nl *who, struct nlmsghdr *n, void *arg)
{
	struct nlmsg_list **linfo = (struct nlmsg_list**)arg;
	struct nlmsg_list *h;
	struct nlmsg_list **lp;

	h = malloc(n->nlmsg_len+sizeof(void*));
	if (h == NULL)
		return -1;

	memcpy(&h->h, n, n->nlmsg_len);
	h->next = NULL;

	for (lp = linfo; *lp; lp = &(*lp)->next);
	*lp = h;

	ll_remember_index(who, n, NULL);
	return 0;
}


int print_linkinfo(struct sockaddr_nl *who, struct nlmsghdr *n, void *arg)
{
	FILE *fp = stdout;
	struct ifinfomsg *ifi = NLMSG_DATA(n);
	struct rtattr * tb[IFLA_MAX+1];
	int len = n->nlmsg_len;
	unsigned m_flag = 0;

	if (n->nlmsg_type != RTM_NEWLINK && n->nlmsg_type != RTM_DELLINK)
		return 0;

	len -= NLMSG_LENGTH(sizeof(*ifi));
	if (len < 0)
		return -1;

	if (filter.ifindex && ifi->ifi_index != filter.ifindex)
		return 0;
	if (filter.up && !(ifi->ifi_flags&IFF_UP))
		return 0;

	memset(tb, 0, sizeof(tb));
	parse_rtattr(tb, IFLA_MAX, IFLA_RTA(ifi), len);
	if (tb[IFLA_IFNAME] == NULL) {
		fprintf(stderr, "BUG: nil ifname\n");
		return -1;
	}
	if (filter.label &&
	    (!filter.family || filter.family == AF_PACKET) &&
	    fnmatch(filter.label, RTA_DATA(tb[IFLA_IFNAME]), 0))
		return 0;

	if (n->nlmsg_type == RTM_DELLINK)
		fprintf(fp, "Deleted ");
	
	fprintf(fp, "%d: %s", ifi->ifi_index,
		tb[IFLA_IFNAME] ? (char*)RTA_DATA(tb[IFLA_IFNAME]) : "<nil>");
	if (tb[IFLA_LINK]) {
		SPRINT_BUF(b1);
		int iflink = *(int*)RTA_DATA(tb[IFLA_LINK]);
		if (iflink == 0)
			fprintf(fp, "@NONE: ");
		else {
			fprintf(fp, "@%s: ", ll_idx_n2a(iflink, b1));
			m_flag = ll_index_to_flags(iflink);
			m_flag = !(m_flag & IFF_UP);
		}
	} else {
		fprintf(fp, ": ");
	}

	if (tb[IFLA_MTU])
		fprintf(fp, "mtu %u ", *(int*)RTA_DATA(tb[IFLA_MTU]));
	if (tb[IFLA_QDISC])
		fprintf(fp, "qdisc %s ", (char*)RTA_DATA(tb[IFLA_QDISC]));
#ifdef IFLA_MASTER
	if (tb[IFLA_MASTER]) {
		SPRINT_BUF(b1);
		fprintf(fp, "master %s ", ll_idx_n2a(*(int*)RTA_DATA(tb[IFLA_MASTER]), b1));
	}
#endif
	
	if (!filter.family || filter.family == AF_PACKET) {
		SPRINT_BUF(b1);
		fprintf(fp, "%s", _SL_);
		fprintf(fp, "    link/%s ", ll_type_n2a(ifi->ifi_type, b1, sizeof(b1)));

		if (tb[IFLA_ADDRESS]) {
			fprintf(fp, "%s", ll_addr_n2a(RTA_DATA(tb[IFLA_ADDRESS]),
						      RTA_PAYLOAD(tb[IFLA_ADDRESS]),
						      ifi->ifi_type,
						      b1, sizeof(b1)));
		}
		if (tb[IFLA_BROADCAST]) {
			if (ifi->ifi_flags&IFF_POINTOPOINT)
				fprintf(fp, " peer ");
			else
				fprintf(fp, " brd ");
			fprintf(fp, "%s", ll_addr_n2a(RTA_DATA(tb[IFLA_BROADCAST]),
						      RTA_PAYLOAD(tb[IFLA_BROADCAST]),
						      ifi->ifi_type,
						      b1, sizeof(b1)));
		}
	}

	fprintf(fp, "\n");
	fflush(fp);
	return 0;
}


int print_addrinfo(struct sockaddr_nl *who, struct nlmsghdr *n, void *arg)
{
	FILE *fp = (FILE*)arg;
	struct ifaddrmsg *ifa = NLMSG_DATA(n);
	int len = n->nlmsg_len;
	struct rtattr * rta_tb[IFA_MAX+1];
	char abuf[256];
	SPRINT_BUF(b1);

	if (n->nlmsg_type != RTM_NEWADDR && n->nlmsg_type != RTM_DELADDR)
		return 0;
	len -= NLMSG_LENGTH(sizeof(*ifa));
	if (len < 0) {
		fprintf(stderr, "BUG: wrong nlmsg len %d\n", len);
		return -1;
	}

	if (filter.flushb && n->nlmsg_type != RTM_NEWADDR)
		return 0;

	memset(rta_tb, 0, sizeof(rta_tb));
	parse_rtattr(rta_tb, IFA_MAX, IFA_RTA(ifa), n->nlmsg_len - NLMSG_LENGTH(sizeof(*ifa)));

	if (!rta_tb[IFA_LOCAL])
		rta_tb[IFA_LOCAL] = rta_tb[IFA_ADDRESS];
	if (!rta_tb[IFA_ADDRESS])
		rta_tb[IFA_ADDRESS] = rta_tb[IFA_LOCAL];

	if (filter.ifindex && filter.ifindex != ifa->ifa_index)
		return 0;
	if ((filter.scope^ifa->ifa_scope)&filter.scopemask)
		return 0;
	if ((filter.flags^ifa->ifa_flags)&filter.flagmask)
		return 0;
	if (filter.label) {
		SPRINT_BUF(b1);
		const char *label;
		if (rta_tb[IFA_LABEL])
			label = RTA_DATA(rta_tb[IFA_LABEL]);
		else
			label = ll_idx_n2a(ifa->ifa_index, b1);
		if (fnmatch(filter.label, label, 0) != 0)
			return 0;
	}
	if (filter.pfx.family) {
		if (rta_tb[IFA_LOCAL]) {
			inet_prefix dst;
			memset(&dst, 0, sizeof(dst));
			dst.family = ifa->ifa_family;
			memcpy(&dst.data, RTA_DATA(rta_tb[IFA_LOCAL]), RTA_PAYLOAD(rta_tb[IFA_LOCAL]));
			if (inet_addr_match(&dst, &filter.pfx, filter.pfx.bitlen))
				return 0;
		}
	}

	if (filter.flushb) {
		struct nlmsghdr *fn;
		if (NLMSG_ALIGN(filter.flushp) + n->nlmsg_len > filter.flushe) {
			if (flush_update())
				return -1;
		}
		fn = (struct nlmsghdr*)(filter.flushb + NLMSG_ALIGN(filter.flushp));
		memcpy(fn, n, n->nlmsg_len);
		fn->nlmsg_type = RTM_DELADDR;
		fn->nlmsg_flags = NLM_F_REQUEST;
		fn->nlmsg_seq = ++filter.rth->seq;
		filter.flushp = (((char*)fn) + n->nlmsg_len) - filter.flushb;
		filter.flushed++;
		if (show_stats < 2)
			return 0;
	}

	if (n->nlmsg_type == RTM_DELADDR)
		fprintf(fp, "Deleted ");

	if (filter.oneline || filter.flushb)
	  fprintf(fp, "%u: %s", ifa->ifa_index, ll_index_to_name(ifa->ifa_index));
	if (ifa->ifa_family == AF_INET)
		fprintf(fp, "    inet ");
	else if (ifa->ifa_family == AF_INET6)
		fprintf(fp, "    inet6 ");
	else if (ifa->ifa_family == AF_DECnet)
		fprintf(fp, "    dnet ");
	else if (ifa->ifa_family == AF_IPX)
		fprintf(fp, "     ipx ");
	else
		fprintf(fp, "    family %d ", ifa->ifa_family);

	if (rta_tb[IFA_LOCAL]) {
		fprintf(fp, "%s", rt_addr_n2a(ifa->ifa_family,
					      RTA_PAYLOAD(rta_tb[IFA_LOCAL]),
					      RTA_DATA(rta_tb[IFA_LOCAL]),
					      abuf, sizeof(abuf)));

		if (rta_tb[IFA_ADDRESS] == NULL ||
		    memcmp(RTA_DATA(rta_tb[IFA_ADDRESS]), RTA_DATA(rta_tb[IFA_LOCAL]), 4) == 0) {
			fprintf(fp, "/%d ", ifa->ifa_prefixlen);
		} else {
			fprintf(fp, " peer %s/%d ",
				rt_addr_n2a(ifa->ifa_family,
					    RTA_PAYLOAD(rta_tb[IFA_ADDRESS]),
					    RTA_DATA(rta_tb[IFA_ADDRESS]),
					    abuf, sizeof(abuf)),
				ifa->ifa_prefixlen);
		}
	}

	if (rta_tb[IFA_BROADCAST]) {
		fprintf(fp, "brd %s ",
			rt_addr_n2a(ifa->ifa_family,
				    RTA_PAYLOAD(rta_tb[IFA_BROADCAST]),
				    RTA_DATA(rta_tb[IFA_BROADCAST]),
				    abuf, sizeof(abuf)));
	}
	if (rta_tb[IFA_ANYCAST]) {
		fprintf(fp, "any %s ",
			rt_addr_n2a(ifa->ifa_family,
				    RTA_PAYLOAD(rta_tb[IFA_ANYCAST]),
				    RTA_DATA(rta_tb[IFA_ANYCAST]),
				    abuf, sizeof(abuf)));
	}

	fprintf(fp, "scope %s ", rtnl_rtscope_n2a(ifa->ifa_scope, b1, sizeof(b1)));
	if (ifa->ifa_flags&IFA_F_SECONDARY) {
		ifa->ifa_flags &= ~IFA_F_SECONDARY;
		fprintf(fp, "secondary ");
	}
	if (ifa->ifa_flags&IFA_F_TENTATIVE) {
		ifa->ifa_flags &= ~IFA_F_TENTATIVE;
		fprintf(fp, "tentative ");
	}
	if (ifa->ifa_flags&IFA_F_DEPRECATED) {
		ifa->ifa_flags &= ~IFA_F_DEPRECATED;
		fprintf(fp, "deprecated ");
	}
	if (!(ifa->ifa_flags&IFA_F_PERMANENT)) {
		fprintf(fp, "dynamic ");
	} else
		ifa->ifa_flags &= ~IFA_F_PERMANENT;
	if (ifa->ifa_flags)
		fprintf(fp, "flags %02x ", ifa->ifa_flags);
	if (rta_tb[IFA_LABEL])
		fprintf(fp, "%s", (char*)RTA_DATA(rta_tb[IFA_LABEL]));
	if (rta_tb[IFA_CACHEINFO]) {
		struct ifa_cacheinfo *ci = RTA_DATA(rta_tb[IFA_CACHEINFO]);
		char buf[128];
		fprintf(fp, "%s", _SL_);
		if (ci->ifa_valid == 0xFFFFFFFFU)
			sprintf(buf, "valid_lft forever");
		else
			sprintf(buf, "valid_lft %dsec", ci->ifa_valid);
		if (ci->ifa_prefered == 0xFFFFFFFFU)
			sprintf(buf+strlen(buf), " preferred_lft forever");
		else
			sprintf(buf+strlen(buf), " preferred_lft %dsec", ci->ifa_prefered);
		fprintf(fp, "       %s", buf);
	}
	fprintf(fp, "\n");
	fflush(fp);
	return 0;
}

static int iproute_flush_cache(void)
{
#define ROUTE_FLUSH_PATH "/proc/sys/net/ipv4/route/flush"

	int len;
	int flush_fd = open (ROUTE_FLUSH_PATH, O_WRONLY);
	char *buffer = "-1";

	if (flush_fd < 0) {
		fprintf (stderr, "Cannot open \"%s\"\n", ROUTE_FLUSH_PATH);
		return -1;
	}

	len = strlen (buffer);
		
	if ((write (flush_fd, (void *)buffer, len)) < len) {
		fprintf (stderr, "Cannot flush routing cache\n");
		return -1;
	}
	close(flush_fd);
	return 0;
}


void ipaddr_reset_filter(int oneline)
{
	memset(&filter, 0, sizeof(filter));
	filter.oneline = oneline;
}

int print_selected_addrinfo(int ifindex, struct nlmsg_list *ainfo, FILE *fp)
{
	for ( ;ainfo ;  ainfo = ainfo->next) {
		struct nlmsghdr *n = &ainfo->h;
		struct ifaddrmsg *ifa = NLMSG_DATA(n);

		if (n->nlmsg_type != RTM_NEWADDR)
			continue;

		if (n->nlmsg_len < NLMSG_LENGTH(sizeof(ifa)))
			return -1;

		if (ifa->ifa_index != ifindex || 
		    (filter.family && filter.family != ifa->ifa_family))
			continue;

		print_addrinfo(NULL, n, fp);
	}
	return 0;
}

int ipaddr_list_or_flush(int argc, char **argv, int flush)
{
	struct nlmsg_list *linfo = NULL;
	struct nlmsg_list *ainfo = NULL;
	struct nlmsg_list *l;
	struct rtnl_handle rth;
	char *filter_dev = NULL;
	int no_link = 0;

	ipaddr_reset_filter(oneline);
	filter.showqueue = 1;
	filter.family=AF_INET;
	if (filter.family == AF_UNSPEC)
		filter.family = preferred_family;


	if (flush) {
		if (argc <= 0) {
			fprintf(stderr, "Flush requires arguments.\n");
			return -1;
		}
		if (filter.family == AF_PACKET) {
			fprintf(stderr, "Cannot flush link addresses.\n");
			return -1;
		}
	}

	while (argc > 0) {
		if (strcmp(*argv, "to") == 0) {
			NEXT_ARG();
			get_prefix(&filter.pfx, *argv, filter.family);
			if (filter.family == AF_UNSPEC)
				filter.family = filter.pfx.family;
		} else if (strcmp(*argv, "scope") == 0) {
			int scope = 0;
			NEXT_ARG();
			filter.scopemask = -1;
			if (rtnl_rtscope_a2n(&scope, *argv)) {
				if (strcmp(*argv, "all") != 0)
					invarg("invalid \"scope\"\n", *argv);
				scope = RT_SCOPE_NOWHERE;
				filter.scopemask = 0;
			}
			filter.scope = scope;
		} else if (strcmp(*argv, "up") == 0) {
			filter.up = 1;
		} else if (strcmp(*argv, "dynamic") == 0) {
			filter.flags &= ~IFA_F_PERMANENT;
			filter.flagmask |= IFA_F_PERMANENT;
		} else if (strcmp(*argv, "permanent") == 0) {
			filter.flags |= IFA_F_PERMANENT;
			filter.flagmask |= IFA_F_PERMANENT;
		} else if (strcmp(*argv, "secondary") == 0) {
			filter.flags |= IFA_F_SECONDARY;
			filter.flagmask |= IFA_F_SECONDARY;
		} else if (strcmp(*argv, "primary") == 0) {
			filter.flags &= ~IFA_F_SECONDARY;
			filter.flagmask |= IFA_F_SECONDARY;
		} else if (strcmp(*argv, "tentative") == 0) {
			filter.flags |= IFA_F_TENTATIVE;
			filter.flagmask |= IFA_F_TENTATIVE;
		} else if (strcmp(*argv, "deprecated") == 0) {
			filter.flags |= IFA_F_DEPRECATED;
			filter.flagmask |= IFA_F_DEPRECATED;
		} else if (strcmp(*argv, "label") == 0) {
			NEXT_ARG();
			filter.label = *argv;
		} else {
			if (strcmp(*argv, "dev") == 0) {
				NEXT_ARG();
			}
			if (filter_dev)
				duparg2("dev", *argv);
			filter_dev = *argv;
		}
		argv++; argc--;
	}

	if (rtnl_open(&rth, 0) < 0)
		exit(1);

	if (rtnl_wilddump_request(&rth, preferred_family, RTM_GETLINK) < 0) {
		perror("Cannot send dump request");
		exit(1);
	}

	if (rtnl_dump_filter(&rth, store_nlmsg, &linfo, NULL, NULL) < 0) {
		fprintf(stderr, "Dump terminated\n");
		exit(1);
	}

	if (filter_dev) {
		filter.ifindex = ll_name_to_index(filter_dev);
		if (filter.ifindex <= 0) {
			fprintf(stderr, "Device \"%s\" does not exist.\n", filter_dev);
			return -1;
		}
	}

	if (flush) {
		int round = 0;
		char flushb[4096-512];

		filter.flushb = flushb;
		filter.flushp = 0;
		filter.flushe = sizeof(flushb);
		filter.rth = &rth;

		for (;;) {
			if (rtnl_wilddump_request(&rth, filter.family, RTM_GETADDR) < 0) {
				perror("Cannot send dump request");
				exit(1);
			}
			filter.flushed = 0;
			if (rtnl_dump_filter(&rth, print_addrinfo, stdout, NULL, NULL) < 0) {
				fprintf(stderr, "Flush terminated\n");
				exit(1);
			}
			if (filter.flushed == 0) {
				if (round == 0) {
					fprintf(stderr, "Nothing to flush.\n");
				} else if (show_stats)
					printf("*** Flush is complete after %d round%s ***\n", round, round>1?"s":"");
				fflush(stdout);
				return 0;
			}
			round++;
			if (flush_update() < 0)
				exit(1);
			if (show_stats) {
				printf("\n*** Round %d, deleting %d addresses ***\n", round, filter.flushed);
				fflush(stdout);
			}
		}
	}

	if (filter.family != AF_PACKET) {
		if (rtnl_wilddump_request(&rth, filter.family, RTM_GETADDR) < 0) {
			perror("Cannot send dump request");
			exit(1);
		}

		if (rtnl_dump_filter(&rth, store_nlmsg, &ainfo, NULL, NULL) < 0) {
			fprintf(stderr, "Dump terminated\n");
			exit(1);
		}
	}

	if (filter.family && filter.family != AF_PACKET) {
		struct nlmsg_list **lp;
		lp=&linfo;

		if (filter.oneline)
			no_link = 1;

		while ((l=*lp)!=NULL) {
			int ok = 0;
			struct ifinfomsg *ifi = NLMSG_DATA(&l->h);
			struct nlmsg_list *a;
			printf("Instance\n");
			for (a=ainfo; a; a=a->next) {
				struct nlmsghdr *n = &a->h;
				struct ifaddrmsg *ifa = NLMSG_DATA(n);

				if (ifa->ifa_index != ifi->ifi_index || 
				    (filter.family && filter.family != ifa->ifa_family))
					continue;
				if ((filter.scope^ifa->ifa_scope)&filter.scopemask)
					continue;
				if ((filter.flags^ifa->ifa_flags)&filter.flagmask)
					continue;
				if (filter.pfx.family || filter.label) {
					struct rtattr *tb[IFA_MAX+1];
					memset(tb, 0, sizeof(tb));
					parse_rtattr(tb, IFA_MAX, IFA_RTA(ifa), IFA_PAYLOAD(n));
					if (!tb[IFA_LOCAL])
						tb[IFA_LOCAL] = tb[IFA_ADDRESS];

					if (filter.pfx.family && tb[IFA_LOCAL]) {
						inet_prefix dst;
						memset(&dst, 0, sizeof(dst));
						dst.family = ifa->ifa_family;
						memcpy(&dst.data, RTA_DATA(tb[IFA_LOCAL]), RTA_PAYLOAD(tb[IFA_LOCAL]));
						if (inet_addr_match(&dst, &filter.pfx, filter.pfx.bitlen))
							continue;
					}
					if (filter.label) {
						SPRINT_BUF(b1);
						const char *label;
						if (tb[IFA_LABEL])
							label = RTA_DATA(tb[IFA_LABEL]);
						else
							label = ll_idx_n2a(ifa->ifa_index, b1);
						if (fnmatch(filter.label, label, 0) != 0)
							continue;
					}
				}

				ok = 1;
				break;
			}
			if (!ok)
				*lp = l->next;
			else
				lp = &l->next;
		}
	}
	
	for (l=linfo; l; l = l->next) {
	  if (1 || no_link) {
	    //no_link) {
		  // || print_linkinfo(NULL, &l->h, stdout) == 0) {
		  struct ifinfomsg *ifi = NLMSG_DATA(&l->h);
			if (filter.family != AF_PACKET)
				print_selected_addrinfo(ifi->ifi_index, ainfo, stdout);
		}
		fflush(stdout);
	}
	fflush(stdout);
	exit(0);
}
*/























