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
#include <ctype.h>

#include "server.h"
#include "save.h"
#include "ftable.h"
#include "constants.h"

/* Threads to serve user requests */
int* new_fd[MAX_CONNECTIONS];
int num_threads = 0;
pthread_t thread[MAX_CONNECTIONS]; 

/*********************************************
 * sig_chld:			             *
 *   	Enables parent to kill the child     *
 *      process. This is necessary because   *
 *      otherwise child process exits but it *
 *      is not killed and thus occupies      *
 *      resources.	                     *
 *      input: int signal                    *
 *      output: void                         *
 *********************************************/
void sig_chld(int signo)
{
	int status, child_val;
	if(waitpid(-1,&status,WNOHANG) <0)
	{
    		perror("waitpid failed\n");
    		return;
   	}
 
   	if(WIFEXITED(status))
	{
    		child_val = WEXITSTATUS(status);
    		printf("Server's child process exited normally with status %d\n\n",child_val);
   	}
}
	
/*********************************************
 * strip:			             *
 *   	Omits unnecessary spaces from the    *
 *      string, thus modifying it            *
 *      input: string that will be modified  *
 *      output: void                         *
 *********************************************/
void strip(char* buf)
{
  int i = 0, j = 0, spaces = 0;
  
  /* eat leading spaces */
  while(isspace(buf[i]))
    i++;

  /* eat spaces between words so that there is only one left */
  while(i<strlen(buf))
    {
      if (!isspace(buf[i]) || spaces == 0)
	{
	  buf[j++] = buf[i];
	  if (isspace(buf[i]))
	    spaces = 1;
	  else
	    spaces = 0;
	  i++;
	}
      else
	i++;
    }
  buf[j] = 0;
}

/*********************************************
 * handle_command:			     *
 *   	Processes user request snd returns   *
 *      some answer back. Flag status        *
 *      indicates if connection should be    *
 *      terminated or not.                   *
 *      input: user request, flag ptr        *
 *      output: answer                       *
 *********************************************/
char* handle_command(char* buf, int* status)
{
  char* result, temp[MED_STRING_LENGTH];
  int i, j;
  /* Clean all unnecessary spaces */
  strip(buf);
  
  /* Handle the command, should be much more user friendly 
     and provide help for incomplete commands */
  if (buf && strlen(buf)>=4 && strncmp(buf,"quit",4) == 0)
    {
      *status = 1;
      result = malloc(80);
      strcpy(result, "Disconnected from SAVE server\nGoodbye!\n\n\n");
      return result;
    }
  else if (buf && strlen(buf)>=3 && strncmp(buf,"get",3) == 0)
    {
      if (buf && strlen(buf)>=10 && strncmp(buf+4,"itable",6) == 0)
	{
	  result = (char*) print_itable();
	  *status = 0;
	  return result;	
	}
      else if (buf && strlen(buf)>=10 && strncmp(buf+4,"ftable",6) == 0)
	{
	  result = (char*) print_ftable();
	  *status = 0;
	  return result;
	}
      else if (buf && strlen(buf)>=9 && strncmp(buf+4,"itree",5) == 0)
	{
	  result = (char*) print_itree();
	  *status = 0;
	  return result;
	}
      else if (buf && strlen(buf)>=7 && strncmp(buf+4,"sas",3) == 0)
	{
	  result = (char*) print_SAS();
	  *status = 0;
	  return result;
	}
      else if (buf && strlen(buf)>=7 && strncmp(buf+4,"int",3) == 0)
	{
	  result = print_interface_table();
	  *status = 0;
	  return result;
	}

      i = 4;
      j = 0;
      while(i<strlen(buf) && isalnum(buf[i]))
	temp[j++] = buf[i++];
      temp[j] = 0;
      result = malloc(LONG_STRING_LENGTH);
      sprintf(result,"get ...%s is invalid option\n",temp);
      *status = 0; 
      return result; 
    }
  i = 0;
  j = 0;
  while(i<strlen(buf) && isalnum(buf[i]))
    temp[j++] = buf[i++];
  temp[j] = 0;
  result = malloc(LONG_STRING_LENGTH);
  sprintf(result,"%s is invalid command\n",temp);
  *status = 0; 
  return result; 
}

/*********************************************
 * accept_connection:			     *
 *   	Server part that displays promp,t    *
 *      reads user request from socket       *
 *      ande returns response                *
 *      input: socket descriptor             *
 *      output: void                         *
 *********************************************/
void accept_connection(int id)
{
  int status, numbytes, i;
  char buf[BUF_LEN], *response;
  if (send(*new_fd[id], "Connected to SAVE server \n\n\n\n", 30, 0) == -1)
    perror("send");
  while(1)
    {
      send(*new_fd[id], "save> ", 6, 0);
      numbytes = recv(*new_fd[id], buf, BUF_LEN, 0);
      buf[numbytes] = 0;
      response = handle_command(buf, &status);
      send(*new_fd[id], response, strlen(response), 0);
      if (status)
	break;
    }
  close(*new_fd[id]);
  
  /* recycle this space for new thread.
     This does not work properly because thread
     ids should be updated too after shifting them */
  for(i=id;i<num_threads-1;i++)
    {
      thread[i] = thread[i+1];
      *new_fd[i] = *new_fd[i+1];
    }
  num_threads--;
}

/*********************************************
 * server_start:                             *
 *      Accepts connections and creates a new*
 *      thread to serve requests             *
 *********************************************/
void server_start()
{
  int sockfd, numbytes, i, on = 1;
  int result;
  struct sockaddr_in my_addr;    
  struct sockaddr_in their_addr; 
  struct sigaction act;
  fd_set readfds;
  int status;
  char buf[BUF_LEN], *response;
  socklen_t sin_size = sizeof(struct sockaddr);

  /* create action handler */
  act.sa_handler = sig_chld;
  sigemptyset(&act.sa_mask);
  act.sa_flags = SA_NOCLDSTOP;
  if(sigaction(SIGCHLD, &act, NULL)<0)
    {
      perror("sigaction failed");
      return;
    }
  
  FD_ZERO(&readfds);
  
  if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) == -1) 
	  {
	    perror("socket");
	    exit(1);
	  }
	
  /* set up my address */
  memset(&my_addr, 0, sizeof(struct sockaddr_in));
  my_addr.sin_family = AF_INET;          
  my_addr.sin_port = htons(SERVERPORT); 
  my_addr.sin_addr.s_addr = INADDR_ANY; 
  
  setsockopt (sockfd, SOL_SOCKET, SO_REUSEADDR, 
	      (void *) &on, sizeof (on));
  setsockopt (sockfd, SOL_SOCKET, SO_REUSEPORT, 
	      (void *) &on, sizeof (on));	
  
  /* bind to the well-known server port */
  if (bind(sockfd, (struct sockaddr *)&my_addr, sizeof(struct sockaddr_in))   == -1) 
    {
      perror("bind");
      return;
    }
  
  listen (sockfd, MAX_CONNECTIONS);
  
  while(1)
    {
      FD_CLR(sockfd, &readfds);
      FD_SET(sockfd, &readfds);
      
      if (select(sockfd+1, &readfds, NULL, NULL, NULL) == -1) {
	perror("select");
	exit(1);
      }
      
      /* New connection request */
      if (FD_ISSET(sockfd, &readfds))
	{
	  if (1) //should be this but for now it just hangs if this is left num_threads<MAX_CONNECTIONS)
	    {
	      new_fd[num_threads] = malloc(sizeof(int));
	      
	      if ((*new_fd[num_threads] = accept(sockfd, (struct sockaddr *)&their_addr,
						 &sin_size)) == -1) {
		perror("accept");
	      }
	      
	      result = connect(*new_fd[num_threads], (struct sockaddr *)&their_addr, sizeof(struct sockaddr));		
	      pthread_create(&thread[num_threads], NULL, (void*)accept_connection, num_threads); 
	      num_threads++;
	    }

	}
    }
}

























