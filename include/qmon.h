/* Monitors packet queue and delivers packets to SAVE application */
#ifndef __QMON_H
#define __QMON_H

#include <linux/netfilter.h>
#include <libipq.h>
#include <stdio.h>

#define BUFSIZE 10000

static void die(struct ipq_handle *h);
void monitor_queue(void);

#endif
