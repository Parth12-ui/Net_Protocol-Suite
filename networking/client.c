#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <stdarg.h>
#include "sham.h"

void sham_log(const char* log_file_path, const char* message, ...) {
    if (getenv("RUDP_LOG") == NULL) return;
    FILE* log_file = fopen(log_file_path, "a");
    if (!log_file) return;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    char time_buffer[80];
    struct tm* tm_info = localtime(&tv.tv_sec);
    strftime(time_buffer, sizeof(time_buffer), "%Y-%m-%d %H:%M:%S", tm_info);
    fprintf(log_file, "[%s.%06ld] [LOG] ", time_buffer, (long)tv.tv_usec);
    va_list args;
    va_start(args, message);
    vfprintf(log_file, message, args);
    va_end(args);
    fprintf(log_file, "\n");
    fclose(log_file);
}

void send_packet(int sockfd, const struct sockaddr* dest_addr, socklen_t addrlen, uint32_t seq, uint32_t ack, uint16_t flags, const char* payload) {
    sham_packet packet;
    memset(&packet, 0, sizeof(sham_packet));
    packet.header.seq_num = htonl(seq);
    packet.header.ack_num = htonl(ack);
    packet.header.flags = htons(flags);
    packet.header.window_size = htons(0); // Client doesn't need to advertise window
    if (payload) {
        strncpy(packet.payload, payload, PAYLOAD_SIZE);
    }
    sendto(sockfd, &packet, sizeof(packet), 0, dest_addr, addrlen);
}

// Function to check if a timeout has occurred
int is_timeout(struct timeval sent_time, int timeout_ms) {
    struct timeval now;
    gettimeofday(&now, NULL);
    long elapsed_ms = (now.tv_sec - sent_time.tv_sec) * 1000 + (now.tv_usec - sent_time.tv_usec) / 1000;
    return elapsed_ms >= timeout_ms;
}

void print_connecting(const char* ip, int port) {
    printf("=======================================\n");
    printf("=         S.H.A.M. Protocol Client    =\n");
    printf("=======================================\n");
    printf("[INFO] Attempting to connect to %s:%d...\n", ip, port);
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage (File Transfer): %s <server_ip> <server_port> <input_file> <output_file_name>\n", argv[0]);
        fprintf(stderr, "Usage (Chat Mode): %s <server_ip> <server_port> --chat\n", argv[0]);
        return 1;
    }
    char* server_ip = argv[1];
    int server_port = atoi(argv[2]);
    int is_chat_mode = 0;
    char* input_file_path = NULL;
    char* output_file_name = NULL;

    if (strcmp(argv[3], "--chat") == 0) {
        is_chat_mode = 1;
    } else {
        if (argc < 5) {
            fprintf(stderr, "Usage (File Transfer): %s <server_ip> <server_port> <input_file> <output_file_name>\n", argv[0]);
            return 1;
        }
        input_file_path = argv[3];
        output_file_name = argv[4];
    }

    int sockfd;
    struct sockaddr_in server_addr;
    if ((sockfd = socket(AF_INET, SOCK_DGRAM, 0)) < 0) exit(EXIT_FAILURE);
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server_port);
    inet_pton(AF_INET, server_ip, &server_addr.sin_addr);

    srand(time(NULL));
    uint32_t client_isn = rand() % 1000;

    print_connecting(server_ip, server_port);
    
    send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), client_isn, 0, SYN_FLAG, NULL);
    sham_log("client.log", "SND SYN SEQ=%u", client_isn);

    sham_packet syn_ack_packet;
    recv(sockfd, &syn_ack_packet, sizeof(syn_ack_packet), 0);
    sham_log("client.log", "RCV SYN-ACK SEQ=%u ACK=%u", ntohl(syn_ack_packet.header.seq_num), ntohl(syn_ack_packet.header.ack_num));

    uint32_t next_seq_num = ntohl(syn_ack_packet.header.ack_num);
    send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), next_seq_num, ntohl(syn_ack_packet.header.seq_num) + 1, ACK_FLAG, NULL);
    sham_log("client.log", "SND ACK FOR SYN");

    printf("[INFO] Connection established successfully!\n");

    if (is_chat_mode) {
        printf("---------------------------------------\n");
        printf("Chat mode enabled. You can now send messages.\n");
        printf("Type '/disconnect' to end session or '/quit' to exit.\n");
        
        int chat_active = 1;
        while (chat_active) {
            printf("> ");
            fflush(stdout);
            
            fd_set read_fds;
            FD_ZERO(&read_fds);
            FD_SET(STDIN_FILENO, &read_fds);
            FD_SET(sockfd, &read_fds);

            int max_fd = (sockfd > STDIN_FILENO) ? sockfd : STDIN_FILENO;
            select(max_fd + 1, &read_fds, NULL, NULL, NULL);

            if (FD_ISSET(STDIN_FILENO, &read_fds)) {
                char buffer[PAYLOAD_SIZE];
                if (fgets(buffer, PAYLOAD_SIZE, stdin) != NULL) {
                    if (strncmp(buffer, "/quit", 5) == 0) {
                        printf("[COMMAND] Disconnecting and quitting.\n");
                        send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), next_seq_num, 0, FIN_FLAG, NULL);
                        chat_active = 0;
                        break;
                    }
                    if (strncmp(buffer, "/disconnect", 11) == 0) {
                        printf("[COMMAND] Disconnecting from server.\n");
                        send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), next_seq_num, 0, FIN_FLAG, NULL);
                        chat_active = 0;
                        continue;
                    }
                    send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), next_seq_num, 0, DATA_FLAG, buffer);
                    next_seq_num += strlen(buffer);
                }
            }

            if (FD_ISSET(sockfd, &read_fds)) {
                sham_packet incoming_packet;
                recv(sockfd, &incoming_packet, sizeof(incoming_packet), 0);
                uint16_t flags = ntohs(incoming_packet.header.flags);
                if (flags & DATA_FLAG) {
                    printf("\rServer: %s> ", incoming_packet.payload);
                    fflush(stdout);
                }
                if(flags & FIN_FLAG) {
                    printf("\n[EVENT] Server initiated disconnect.\n");
                    chat_active = 0;
                }
            }
        }
    } else { 
        send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), next_seq_num, 0, DATA_FLAG, output_file_name);
        sham_log("client.log", "SND DATA SEQ=%u LEN=%zu", next_seq_num, strlen(output_file_name));
        next_seq_num += strlen(output_file_name);

        FILE* file = fopen(input_file_path, "rb");
        if (!file) exit(EXIT_FAILURE);

        sent_packet_info window[SENDER_WINDOW_SIZE];
        memset(window, 0, sizeof(window));
        uint32_t send_base = next_seq_num;
        int file_done = 0;

        struct timeval read_timeout;
        read_timeout.tv_sec = 0;
        read_timeout.tv_usec = 10000;
        setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &read_timeout, sizeof(read_timeout));
        
        while (!file_done || send_base < next_seq_num) {
            while (next_seq_num < send_base + (SENDER_WINDOW_SIZE * PAYLOAD_SIZE) && !file_done) {
                char buffer[PAYLOAD_SIZE];
                size_t bytes_read = fread(buffer, 1, PAYLOAD_SIZE - 1, file);
                if (bytes_read > 0) {
                    buffer[bytes_read] = '\0';
                    int win_index = (next_seq_num / PAYLOAD_SIZE) % SENDER_WINDOW_SIZE;
                    send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), next_seq_num, 0, DATA_FLAG, buffer);
                    sham_log("client.log", "SND DATA SEQ=%u LEN=%zu", next_seq_num, bytes_read);
                    window[win_index].packet.header.seq_num = htonl(next_seq_num);
                    strncpy(window[win_index].packet.payload, buffer, PAYLOAD_SIZE);
                    gettimeofday(&window[win_index].time_sent, NULL);
                    window[win_index].is_acked = 0;
                    next_seq_num += bytes_read;
                } else {
                    file_done = 1;
                }
            }

            sham_packet ack_packet;
            if (recv(sockfd, &ack_packet, sizeof(ack_packet), 0) > 0) {
                uint32_t ack_num = ntohl(ack_packet.header.ack_num);
                sham_log("client.log", "RCV ACK=%u WIN=%u", ack_num, ntohs(ack_packet.header.window_size));
                if (ack_num > send_base) send_base = ack_num;
            }
            
            for (int i = 0; i < SENDER_WINDOW_SIZE; i++) {
                uint32_t pkt_seq = ntohl(window[i].packet.header.seq_num);
                if (pkt_seq >= send_base && pkt_seq < next_seq_num && !window[i].is_acked) {
                     if (is_timeout(window[i].time_sent, RTO_MS)) {
                         sham_log("client.log", "TIMEOUT SEQ=%u", pkt_seq);
                         send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), pkt_seq, 0, DATA_FLAG, window[i].packet.payload);
                         sham_log("client.log", "RETX DATA SEQ=%u LEN=%zu", pkt_seq, strlen(window[i].packet.payload));
                         gettimeofday(&window[i].time_sent, NULL);
                     }
                }
            }
        }
        fclose(file);
        printf("[INFO] File transfer complete.\n");
    }
    
    printf("[INFO] Closing connection...\n");
    uint32_t client_fin_seq = next_seq_num;
    send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), client_fin_seq, 0, FIN_FLAG, NULL);
    sham_log("client.log", "SND FIN SEQ=%u", client_fin_seq);

    sham_packet ack_of_fin;
    recv(sockfd, &ack_of_fin, sizeof(ack_of_fin), 0);
    sham_log("client.log", "RCV ACK FOR FIN");
    
    sham_packet server_fin;
    recv(sockfd, &server_fin, sizeof(server_fin), 0);
    sham_log("client.log", "RCV FIN SEQ=%u", ntohl(server_fin.header.seq_num));

    send_packet(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr), client_fin_seq + 1, ntohl(server_fin.header.seq_num) + 1, ACK_FLAG, NULL);
    sham_log("client.log", "SND ACK FOR FIN");

    close(sockfd);
    printf("[INFO] Client has shut down.\n");
    return 0;
}