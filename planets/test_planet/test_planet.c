#include <stdlib.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <string.h>
#include <unistd.h>

#define LISTENQ 1024

/*
Simple planet - a grid with a single outpost marked X, rovers may only move up, down, left, right. Single rover for now.

Rover Protocol:
Send single bytes to rover port.
- 0x00 for left
- 0x01 for up
- 0x02 for right
- 0x03 for down
- Rover receives "0x04" to complete mission.

Win condition:
- Move to the outpost.
*/

// rover spawns in (0,0)
int rover_x = 0;
int rover_y = 0;

// outpost spawns in (4,5)
int outpost_x = 4;
int outpost_y = 5;

void gai_error(int code, char *msg) { /* getaddrinfo-style error */
  fprintf(stderr, "%s: %s\n", msg, gai_strerror(code));
  exit(0);
}

int open_listenfd(char *port) {
  struct addrinfo hints, *listp, *p;
  int listenfd, rc, optval = 1;

  /* Get a list of potential server addresses */
  memset(&hints, 0, sizeof(struct addrinfo));
  hints.ai_socktype = SOCK_STREAM;             /* Accept connections */
  hints.ai_flags = AI_PASSIVE | AI_ADDRCONFIG; /* ... on any IP address */
  hints.ai_flags |= AI_NUMERICSERV;            /* ... using port number */
  if ((rc = getaddrinfo(NULL, port, &hints, &listp)) != 0)
    gai_error(rc, "getaddrinfo error");

  /* Walk the list for one that we can bind to */
  for (p = listp; p; p = p->ai_next) {
    /* Create a socket descriptor */
    if ((listenfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) < 0)
      continue; /* Socket failed, try the next */

    /* Eliminates "Address already in use" error from bind */
    setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, (const void *)&optval,
               sizeof(int));

    /* Bind the descriptor to the address */
    if (bind(listenfd, p->ai_addr, p->ai_addrlen) == 0)
      break;         /* Success */
    close(listenfd); /* Bind failed, try the next */
  }

  /* Clean up */
  freeaddrinfo(listp);
  if (!p) /* No address worked */
    return -1;

  /* Make it a listening socket ready to accept connection requests */
  if (listen(listenfd, LISTENQ) < 0) {
    close(listenfd);
    return -1;
  }
  return listenfd;
}

void print_current_position(){
    printf("rover position: (%i, %i)\n", rover_x, rover_y);
}

int main(int argc, char *argv[]){
    if(argc != 2){
        printf("usage: %s <rover port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    int listen_fd = open_listenfd(argv[1]);
    if(listen_fd == -1){
        printf("open_listenfd failed\n");
        exit(EXIT_FAILURE); 
    }
    
    printf("listening for a connection\n");
    
    int connfd;
    connfd = accept(listen_fd, NULL, NULL);
    if(connfd == -1){
        printf("accept failed\n");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }
    printf("connection succeeded\n");
    
    ssize_t r;
    char byte;
    while(rover_x != outpost_x || rover_y != outpost_y){
        r = recv(connfd, &byte, 1, 0);
        if(r == -1){
            printf("recv failed\n");
            continue;
        }else if(r == 0){
            printf("connection closed, you lose\n");
            exit(EXIT_FAILURE);
        }
        switch(byte){
            case 0: {
                rover_x--;
                break;
            }
            case 1: {
                rover_y++;
                break;
            }
            case 2: {
                rover_x++;
                break;
            }
            case 3: {
                rover_y--;
                break;
            }
            default: {
                continue;
            }
        }
        print_current_position();
    }
    
    byte = 0x04;
    r = send(connfd, &byte, 1, 0);
    if(r == -1){
        printf("send failed\n");
        close(listen_fd);
        close(connfd);
        exit(EXIT_FAILURE);
    }
    printf("Win!\n");
    close(listen_fd);
    close(connfd);
    exit(EXIT_SUCCESS);
    
}