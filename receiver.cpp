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
#define MAX_FRAMES 20000

unsigned char data_buf[MAX_FRAMES][PAYLOAD_BYTES];
int has_data[MAX_FRAMES];

unsigned char fec_buf[MAX_FRAMES][PAYLOAD_BYTES];
int has_fec[MAX_FRAMES];

int sent_to_player[MAX_FRAMES];

int out_fd;
struct sockaddr_in player_addr;
uint32_t max_received_seq = 0;

void send_to_player(uint32_t seq, unsigned char *payload) {
    if (seq >= MAX_FRAMES || sent_to_player[seq]) return;
    
    unsigned char pkt[FRAME_BYTES];
    uint32_t net_seq = htonl(seq);
    memcpy(pkt, &net_seq, 4);
    memcpy(pkt + 4, payload, PAYLOAD_BYTES);
    
    sendto(out_fd, (const char*)pkt, FRAME_BYTES, 0, (struct sockaddr *)&player_addr, sizeof(player_addr));
    sent_to_player[seq] = 1;
}

void try_recover() {
    int changed = 1;
    while (changed) {
        changed = 0;
        
        // Scan around the most recent packets to recover
        uint32_t start_seq = (max_received_seq > 50) ? (max_received_seq - 50) : 0;
        
        for (uint32_t seq = start_seq; seq <= max_received_seq + 2; seq++) {
            if (seq >= MAX_FRAMES || !has_fec[seq]) continue;
            
            if (seq < 1) continue;
            uint32_t s0 = seq;
            uint32_t s1 = seq - 1;
            
            int has_s0 = has_data[s0];
            int has_s1 = has_data[s1];
            
            if (has_s1 && !has_s0) {
                // Recover s0
                for (int i = 0; i < PAYLOAD_BYTES; i++) {
                    data_buf[s0][i] = fec_buf[seq][i] ^ data_buf[s1][i];
                }
                has_data[s0] = 1;
                send_to_player(s0, data_buf[s0]);
                changed = 1;
            } else if (has_s0 && !has_s1) {
                // Recover s1
                for (int i = 0; i < PAYLOAD_BYTES; i++) {
                    data_buf[s1][i] = fec_buf[seq][i] ^ data_buf[s0][i];
                }
                has_data[s1] = 1;
                send_to_player(s1, data_buf[s1]);
                changed = 1;
            }
        }
    }
}

int main(void) {
#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
    
    int in_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in in_addr = {0};
    in_addr.sin_family = AF_INET;
    in_addr.sin_port = htons(47002);
    in_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    if (bind(in_fd, (struct sockaddr *)&in_addr, sizeof(in_addr)) < 0) {
        perror("bind 47002");
        return 1;
    }

    out_fd = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&player_addr, 0, sizeof(player_addr));
    player_addr.sin_family = AF_INET;
    player_addr.sin_port = htons(47020);
    player_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    memset(has_data, 0, sizeof(has_data));
    memset(has_fec, 0, sizeof(has_fec));
    memset(sent_to_player, 0, sizeof(sent_to_player));

    unsigned char buf[2048];
    for (;;) {
        int n = recvfrom(in_fd, (char*)buf, sizeof(buf), 0, NULL, NULL);
        if (n <= 0) continue;
        if (n < FRAME_BYTES) continue;

        uint32_t raw_seq;
        memcpy(&raw_seq, buf, 4);
        raw_seq = ntohl(raw_seq);
        
        uint32_t seq = raw_seq & ~FEC_FLAG;
        int is_fec = (raw_seq & FEC_FLAG) != 0;
        
        if (seq >= MAX_FRAMES) continue;
        
        if (seq > max_received_seq) {
            max_received_seq = seq;
        }
        
        unsigned char *payload = buf + 4;
        
        if (is_fec) {
            memcpy(fec_buf[seq], payload, PAYLOAD_BYTES);
            has_fec[seq] = 1;
        } else {
            memcpy(data_buf[seq], payload, PAYLOAD_BYTES);
            has_data[seq] = 1;
            send_to_player(seq, payload);
        }
        
        try_recover();
    }
    return 0;
}
