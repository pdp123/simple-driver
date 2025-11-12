// driver.c - simple user-space "driver" using a named FIFO as the device file.
// Build: gcc -o driver driver.c

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <signal.h>

#define DEVICE_PATH "/tmp/simple_dev"
#define MAX_PAYLOAD 256
#define RESP_NAME_LEN 64

// Command codes (like ioctl or ioctl-like requests)
enum {
    CMD_PING = 1,
    CMD_GET_STATUS = 2,
    CMD_SET_LED = 3
};

// Message structure exchanged over the FIFO.
// We use fixed-size fields to keep simple and avoid packing issues.
typedef struct {
    int cmd;                      // command code (CMD_*)
    int arg;                      // integer argument (e.g., LED value)
    char resp_fifo[RESP_NAME_LEN];// client's response FIFO path
    char payload[MAX_PAYLOAD];    // optional text payload
} dev_msg_t;

static int keep_running = 1;
static int virtual_led = 0; // driver internal state

void handle_signal(int sig) {
    (void)sig;
    keep_running = 0;
}

int main(void) {
    int fd = -1;

    // install signal handler so we can cleanup on Ctrl+C
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    // create device FIFO if it doesn't exist
    if (mkfifo(DEVICE_PATH, 0666) == -1) {
        if (errno != EEXIST) {
            perror("mkfifo");
            return 1;
        }
    }

    printf("Driver: device FIFO at %s\n", DEVICE_PATH);
    printf("Driver: starting main loop. Ctrl+C to stop.\n");

    // open FIFO for reading (and writing to prevent EOF when no writers)
    fd = open(DEVICE_PATH, O_RDWR);
    if (fd == -1) {
        perror("open device fifo");
        return 1;
    }

    while (keep_running) {
        dev_msg_t msg;
        ssize_t r = read(fd, &msg, sizeof(msg));
        if (r == -1) {
            if (errno == EINTR) continue; // interrupted by signal, loop
            perror("read");
            break;
        }
        if (r == 0) {
            // no writers currently; sleep briefly and continue
            usleep(100000); // 100 ms
            continue;
        }
        // ensure strings are NUL-terminated
        msg.resp_fifo[RESP_NAME_LEN-1] = '\0';
        msg.payload[MAX_PAYLOAD-1] = '\0';

        // prepare response
        dev_msg_t resp;
        memset(&resp, 0, sizeof(resp));
        resp.cmd = msg.cmd;

        if (msg.cmd == CMD_PING) {
            snprintf(resp.payload, MAX_PAYLOAD, "PONG from driver (LED=%d)\n", virtual_led);
        } else if (msg.cmd == CMD_GET_STATUS) {
            resp.arg = virtual_led;
            snprintf(resp.payload, MAX_PAYLOAD, "STATUS: LED=%d\n", virtual_led);
        } else if (msg.cmd == CMD_SET_LED) {
            virtual_led = msg.arg ? 1 : 0;
            snprintf(resp.payload, MAX_PAYLOAD, "OK: LED set to %d\n", virtual_led);
        } else {
            snprintf(resp.payload, MAX_PAYLOAD, "ERR: unknown cmd %d\n", msg.cmd);
        }

        // if client provided a response FIFO, write back there
        if (msg.resp_fifo[0] != '\0') {
            int rfd = open(msg.resp_fifo, O_WRONLY | O_NONBLOCK);
            if (rfd != -1) {
                write(rfd, &resp, sizeof(resp));
                close(rfd);
            } else {
                // failing to open client FIFO is normal if client exited
                // print debug to stdout
                fprintf(stderr, "Driver: could not open client FIFO %s: %s\n",
                        msg.resp_fifo, strerror(errno));
            }
        } else {
            // no response FIFO: just print response to driver's stdout
            printf("Driver: %s", resp.payload);
        }
    }

    close(fd);
    unlink(DEVICE_PATH);
    printf("Driver: exiting, cleaned up %s\n", DEVICE_PATH);
    return 0;
}
