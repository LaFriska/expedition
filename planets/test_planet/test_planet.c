#include <stdlib.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

#define LISTENQ 1024
#define MAP_COLS 16
#define MAP_ROWS 16
#define VISION_DEPTH 3
#define SEED 1234

/*
test planet 2.0:
- Map is 256 by 256, rover knows its own coordinates and can see some blocks forward.
- Each grid has a 1/10 chance there is an obstacle (rock)
- Outpost is randomly placed
- Rover is placed randomly.
- Win condition: find the outpost

Rover protocol:
- 0 means left
- 1 means up
- 2 means right
- 3 means down

Rover vision:
Row by row starting from the row nearest to the rover.
First row the rover always sees 3 blocks, then increases by 2
symmetrically (triangle shape). Message prepended with its length.
If any of these blocks are out of bounds, then the character is replaced with a hashtag '#'.
For example, if rover receives @..#@.@.##$.@.@. 

It means the rover sees:
       $.@.@
       @.@.
       @..
        1

In this case, we have a vision depth of 3.
*/

/*
Map is stored as ASCII. 
- full stop character means empty
- @ means rock
- $ means outpost.
- number means rover.

*/
char map[MAP_ROWS][MAP_COLS];

typedef enum {
  LEFT,
  UP,
  RIGHT,
  DOWN
} direction_t;

int rover_r;
int rover_c;
int outpost_r;
int outpost_c;

direction_t rover_direction = UP;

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

void generate_map(){
    for(int r = 0; r < MAP_ROWS; r++){
        for(int c = 0; c < MAP_COLS; c++){
            if(rand() % 10 == 0){
                map[r][c] = '@';
            }else{
                map[r][c] = '.';
            }
        }
    }
    
    outpost_r = rand() % MAP_ROWS;
    outpost_c = rand() % MAP_COLS;
    map[outpost_r][outpost_c] = '$';
    
    // if rover lands on outpost first try, keep trying.
    do{
        rover_r = rand() % MAP_ROWS;
        rover_c = rand() % MAP_COLS;
    }while(rover_r == outpost_r && rover_c == outpost_c);
    map[rover_r][rover_c] = '1';
}

void print_map(){
    for(int r = 0; r < MAP_ROWS; r++)
        putchar('-');
    putchar('\n');
    for(int r = 0; r < MAP_ROWS; r++){
        for(int c = 0; c < MAP_COLS; c++){
            putchar(map[r][c]);
        }
        putchar('\n');
    }
    for(int r = 0; r < MAP_ROWS; r++)
        putchar('-');
    putchar('\n');
}

/*
Sends vision information to the rover.
*/
int send_vision(int connfd){
    int r_delta_1, c_delta_1;
    int r_delta_2, c_delta_2;
    switch(rover_direction){
        case LEFT:
            r_delta_1 = 0;
            c_delta_1 = -1;
            r_delta_2 = -1;
            c_delta_2 = 0;
            break;
        case UP:
            r_delta_1 = -1;
            c_delta_1 = 0;
            r_delta_2 = 0;
            c_delta_2 = 1;
            break;
        case RIGHT:
            r_delta_1 = 0;
            c_delta_1 = 1;
            r_delta_2 = 1;
            c_delta_2 = 0;
            break;
        case DOWN:
            r_delta_1 = 1;
            c_delta_1 = 0;
            r_delta_2 = 0;
            c_delta_2 = -1;
            break;
        default:
            printf("unknown rover direction detected\n");
            return -1;
    }
    
    // calculate the number of bytes we need to store message.
    // sum 2i + n
    // = n + sum 2i
    // = n + 2 sum i
    // then
    // sum i = (n / 2) * (1 + n)
    // => sum 2i + n = n + 2 * ((n + n*2)/2)
    int n = VISION_DEPTH + 1;
    int sz = n + 2 * ((n+n*2)/2);
    sz--; // minus the initial 1 in the geometric sequence.
    char *message = (char *) malloc(sz);
    int i = 0;
    int r, c;
    for(int depth = 1; depth <= VISION_DEPTH; depth++){
        r = rover_r + r_delta_1 * depth + -1 * r_delta_2 * depth;
        c = rover_c + c_delta_1 * depth + -1 * c_delta_2 * depth;
        for(int j = 0; j < 2 * depth + 1; j++){
            printf("(%i, %i)\n", r, c);
            if(r < 0 || r >= MAP_ROWS || c < 0 || c >= MAP_COLS){
                message[i] = '#';
            }else{
                message[i] = map[r][c];
            }
            i++;
            r += r_delta_2;
            c += c_delta_2;
        }
        
    }
    
    printf("vision message: %s\n", message);
    
    // first send length;
    int res = send(connfd, &sz, sizeof(int), 0);
    if(res != sizeof(int)){
        perror("send");
        return -1;
    }
    //now send the msg
    res = send(connfd, message, sz, 0);
    if(res != sz){
        perror("send");
        return -1;
    }
    
    return 0;
}

/*
Serves one connection to a rover, return whether or not the game has won.
*/
int serve_rover(int connfd){
    ssize_t r;
    char byte;
    int new_rover_r, new_rover_c;
    direction_t new_rover_direction;
    while(rover_r != outpost_r || rover_c != outpost_c){
        new_rover_r = rover_r;
        new_rover_c = rover_c;
        new_rover_direction = rover_direction;
        print_map();
        send_vision(connfd);
        r = recv(connfd, &byte, 1, 0);
        if(r == -1){
            printf("recv failed\n");
            continue;
        }else if(r == 0){
            printf("connection closed\n");
            return 0;
        }
        new_rover_direction = (direction_t) byte;
        switch(new_rover_direction){
            case LEFT: {
                new_rover_c--; //left
                break;
            }
            case UP: {
                new_rover_r--; //up
                break;
            }
            case RIGHT: {
                new_rover_c++; //right
                break;
            }
            case DOWN: {
                new_rover_r++; //down
                break;
            }
            default: {
                continue;
            }
        }
        
        if(new_rover_r < 0 || new_rover_r >= MAP_ROWS || new_rover_c < 0 || new_rover_c > MAP_COLS){
            continue;
        }
        if(map[new_rover_r][new_rover_c] == '@'){
            continue;
        }
        rover_direction = new_rover_direction;
        map[rover_r][rover_c] = '.';
        map[new_rover_r][new_rover_c] = '1';
        rover_r = new_rover_r;
        rover_c = new_rover_c;
    }
    
    byte = 0x04;
    r = send(connfd, &byte, 1, 0);
    if(r == -1){
        printf("send failed\n");
    }
    print_map();
    printf("Win!\n");
    return 1;
}

int main(int argc, char *argv[]){
    if(argc != 2){
        printf("usage: %s <rover port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    srand(SEED);
    generate_map();
    print_map();
    int listen_fd = open_listenfd(argv[1]);
    if(listen_fd == -1){
        printf("open_listenfd failed\n");
        exit(EXIT_FAILURE); 
    }
    
    printf("listening for a connection\n");
    
    while(1){
        int connfd;
        connfd = accept(listen_fd, NULL, NULL);
        if(connfd == -1){
            printf("accept failed\n");
            close(listen_fd);
            exit(EXIT_FAILURE);
        }
        printf("connection succeeded\n");
        int res = serve_rover(connfd);
        close(connfd);
        if(res){
            break;
        }
    }
    close(listen_fd);
    exit(EXIT_SUCCESS);
}