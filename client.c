// client.c - simple client to talk to driver FIFO
// Build: gcc -o client client.c

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>

#define DEVICE_PATH "/tmp/simple_dev"
#define MAX_PAYLOAD 256
#define RESP_NAME_LEN 64

typedef struct {
    int cmd;
    int arg;
    char resp_fifo[RESP_NAME_LEN];
    char payload[MAX_PAYLOAD];
} dev_msg_t;

void usage(const char *prog) {
    fprintf(stderr, "Usage: %s ping | status | set_led <0|1>\n", prog);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    int cmd = 0;
    int arg = 0;
    if (strcmp(argv[1], "ping") == 0) {
        cmd = 1;
    } else if (strcmp(argv[1], "status") == 0) {
        cmd = 2;
    } else if (strcmp(argv[1], "set_led") == 0) {
        if (argc < 3) { usage(argv[0]); return 1; }
        cmd = 3;
        arg = atoi(argv[2]) ? 1 : 0;
    } else {
        usage(argv[0]);
        return 1;
    }

    // create a response FIFO unique to this process
    char resp_path[128];
    snprintf(resp_path, sizeof(resp_path), "/tmp/simple_resp_%d", (int)getpid());
    if (mkfifo(resp_path, 0666) == -1) {
        if (errno != EEXIST) {
            perror("mkfifo resp");
            return 1;
        }
    }

    // open device FIFO for writing
    int dfd = open(DEVICE_PATH, O_WRONLY);
    if (dfd == -1) {
        perror("open device");
        unlink(resp_path);
        return 1;
    }

    dev_msg_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.cmd = cmd;
    msg.arg = arg;
    strncpy(msg.resp_fifo, resp_path, RESP_NAME_LEN-1);

    // send request
    if (write(dfd, &msg, sizeof(msg)) == -1) {
        perror("write to device");
        close(dfd);
        unlink(resp_path);
        return 1;
    }

    close(dfd); // close our write-end; driver may open and respond

    // open response FIFO and block waiting for driver reply
    int rfd = open(resp_path, O_RDONLY);
    if (rfd == -1) {
        perror("open resp fifo");
        unlink(resp_path);
        return 1;
    }

    dev_msg_t resp;
    ssize_t r = read(rfd, &resp, sizeof(resp));
    if (r > 0) {
        resp.payload[MAX_PAYLOAD-1] = '\0';
        printf("Client: got response: %s", resp.payload);
    } else if (r == 0) {
        printf("Client: no response (driver closed)\n");
    } else {
        perror("read resp");
    }

    close(rfd);
    unlink(resp_path);
    return 0;
}
