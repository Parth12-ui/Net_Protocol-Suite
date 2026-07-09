#ifndef SHAM_H
#define SHAM_H

#include <stdint.h>
#include <sys/time.h>
#include <stdarg.h>

// Control flags
#define SYN_FLAG 0x1
#define ACK_FLAG 0x2
#define FIN_FLAG 0x4
#define DATA_FLAG 0x8 // To distinguish data packets from pure ACKs

// Constants
#define PAYLOAD_SIZE 1024
#define RTO_MS 500       // Retransmission Timeout in milliseconds
#define SENDER_WINDOW_SIZE 10 // Max number of un-acked packets in flight

// Defines the S.H.A.M. packet header
typedef struct {
    uint32_t seq_num;
    uint32_t ack_num;
    uint16_t flags;
    uint16_t window_size; // For flow control
} __attribute__((packed)) sham_header;

// The full packet structure
typedef struct {
    sham_header header;
    char payload[PAYLOAD_SIZE];
} __attribute__((packed)) sham_packet;

// Structure to manage sent packets for retransmission
typedef struct {
    sham_packet packet;
    struct timeval time_sent;
    int is_acked;
} sent_packet_info;


// Function prototype for logging
void sham_log(const char* log_file_path, const char* message, ...);

#endif