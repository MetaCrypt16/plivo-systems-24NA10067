#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define PAYLOAD_BYTES 160
#define HEADER_BYTES 4
#define FRAME_BYTES (HEADER_BYTES + PAYLOAD_BYTES)
#define FEC_FLAG 0x80000000

// History buffer
unsigned char history[256][PAYLOAD_BYTES];
int history_present[256];

void send_packet(int fd, struct sockaddr_in *relay, uint32_t seq, unsigned char *payload) {
    unsigned char pkt[FRAME_BYTES];
    uint32_t net_seq = htonl(seq);
    memcpy(pkt, &net_seq, 4);
    memcpy(pkt + 4, payload, PAYLOAD_BYTES);
    sendto(fd, (const char*)pkt, FRAME_BYTES, 0, (struct sockaddr *)relay, sizeof(*relay));
}

int main(void) {
#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
    
    int in_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in in_addr = {0};
    in_addr.sin_family = AF_INET;
    in_addr.sin_port = htons(47010);
    in_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    if (bind(in_fd, (struct sockaddr *)&in_addr, sizeof(in_addr)) < 0) {
        perror("bind 47010");
        return 1;
    }

    int out_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in relay = {0};
    relay.sin_family = AF_INET;
    relay.sin_port = htons(47001);
    relay.sin_addr.s_addr = inet_addr("127.0.0.1");

    memset(history_present, 0, sizeof(history_present));

    unsigned char buf[2048];
    for (;;) {
        int n = recvfrom(in_fd, (char*)buf, sizeof(buf), 0, NULL, NULL);
        if (n <= 0) continue;
        if (n < FRAME_BYTES) continue;

        uint32_t seq;
        memcpy(&seq, buf, 4);
        seq = ntohl(seq);

        unsigned char *payload = buf + 4;
        
        // Store in history
        uint8_t idx = (uint8_t)(seq % 256);
        memcpy(history[idx], payload, PAYLOAD_BYTES);
        history_present[idx] = 1;

        // 1. Send data packet
        send_packet(out_fd, &relay, seq, payload);

        // 2. Compute and send FEC packet if applicable
        if (seq >= 1 && (seq % 10 != 0)) {
            uint8_t idx1 = (uint8_t)((seq - 1) % 256);
            if (history_present[idx1]) {
                unsigned char fec_payload[PAYLOAD_BYTES];
                for (int i = 0; i < PAYLOAD_BYTES; i++) {
                    fec_payload[i] = payload[i] ^ history[idx1][i];
                }
                send_packet(out_fd, &relay, seq | FEC_FLAG, fec_payload);
            }
        }
    }
    return 0;
}
