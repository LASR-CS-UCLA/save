/* Structure for telnet server that
   gathers client requests and returns
   requested data structures */
  
#ifndef __SERVER_H
#define __SERVER_H

#define SERVERPORT 7778
#define SO_REUSEPORT 15
#define MAX_CONNECTIONS 200
#define BUF_LEN 100

void server_start();

#endif
