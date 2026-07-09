#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <openssl/evp.h>
#include <openssl/md5.h>
#include <stdarg.h>
#include <time.h>
#include "sham.h"

// Function to calculate and print MD5 checksum using the modern EVP API
void calculate_and_print_md5(const char* filename) {
    unsigned char c[MD5_DIGEST_LENGTH];
    FILE *inFile = fopen(filename, "rb");
    if (inFile == NULL) {
        printf("MD5: <error_opening_file>\n");
        return;
    }

    EVP_MD_CTX *mdctx;
    const EVP_MD *md = EVP_md5();
    int bytes;
    unsigned char data[1024];

    mdctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(mdctx, md, NULL);

    while ((bytes = fread(data, 1, 1024, inFile)) != 0) {
        EVP_DigestUpdate(mdctx, data, bytes);
    }

    unsigned int md_len;
    EVP_DigestFinal_ex(mdctx, c, &md_len);
    EVP_MD_CTX_free(mdctx);

    printf("MD5: ");
    for(unsigned int i = 0; i < md_len; i++) {
        printf("%02x", c[i]);
    }
    printf("\n");

    fclose(inFile);
}


// Function to log events with a timestamp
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

// Helper to create and send a packet
void send_packet(int sockfd, const struct sockaddr* dest_addr, socklen_t addrlen, uint32_t seq, uint32_t ack, uint16_t flags, uint16_t win_size, const char* payload) {
    sham_packet packet;
    memset(&packet, 0, sizeof(sham_packet));
    packet.header.seq_num = htonl(seq);
    packet.header.ack_num = htonl(ack);
    packet.header.flags = htons(flags);
    packet.header.window_size = htons(win_size);
    if (payload) strncpy(packet.payload, payload, PAYLOAD_SIZE);
    sendto(sockfd, &packet, sizeof(packet), 0, dest_addr, addrlen);
}

// --- UI Helper Functions ---
void print_welcome() {
    printf("=======================================\n");
    printf("=         S.H.A.M. Protocol Server    =\n");
    printf("=======================================\n");
}

void print_listening(int port, int is_chat, float loss) {
    printf("\n[INFO] Server is now listening on port %d\n", port);
    printf("[INFO] Mode: %s\n", is_chat ? "Chat" : "File Transfer");
    if (loss > 0) {
        printf("[INFO] Packet loss simulation enabled: %.2f%%\n", loss * 100);
    }
    printf("---------------------------------------\n");
    printf("Waiting for a client to connect...\n");
}

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 4) {
        fprintf(stderr, "Usage: %s <port> [--chat] [loss_rate]\n", argv[0]);
        return 1;
    }
    int port = atoi(argv[1]);
    int is_chat_mode = 0;
    float loss_rate = 0.0;
    srand(time(NULL));

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--chat") == 0) is_chat_mode = 1;
        else loss_rate = atof(argv[i]);
    }

    int sockfd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);

    if ((sockfd = socket(AF_INET, SOCK_DGRAM, 0)) < 0) exit(EXIT_FAILURE);
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(sockfd, (const struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) exit(EXIT_FAILURE);

    uint32_t expected_seq_num = 0;
    char output_filename[256] = {0};
    int connection_active = 0;

    print_welcome();
    print_listening(port, is_chat_mode, loss_rate);

    while (1) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(sockfd, &read_fds);
        if (is_chat_mode) {
            FD_SET(STDIN_FILENO, &read_fds);
        }

        int max_fd = (sockfd > STDIN_FILENO) ? sockfd : STDIN_FILENO;
        select(max_fd + 1, &read_fds, NULL, NULL, NULL);

        if (FD_ISSET(sockfd, &read_fds)) {
            sham_packet packet;
            ssize_t n_bytes = recvfrom(sockfd, &packet, sizeof(packet), 0, (struct sockaddr *)&client_addr, &client_len);

            if (n_bytes > 0) {
                 uint32_t seq_num = ntohl(packet.header.seq_num);
                 uint32_t ack_num = ntohl(packet.header.ack_num);
                 uint16_t flags = ntohs(packet.header.flags);

                if (flags & SYN_FLAG) {
                    printf("\n[EVENT] Client connection request received.\n");
                    sham_log("server.log", "RCV SYN SEQ=%u", seq_num);
                    expected_seq_num = seq_num + 1;
                    uint32_t server_isn = rand() % 1000;
                    send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, server_isn, expected_seq_num, SYN_FLAG | ACK_FLAG, 8192, NULL);
                    sham_log("server.log", "SND SYN-ACK SEQ=%u ACK=%u", server_isn, expected_seq_num);
                } else if (flags & ACK_FLAG && !(flags & DATA_FLAG)) {
                    if (!connection_active) {
                        printf("[EVENT] Connection established with %s:%d\n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
                        if(is_chat_mode) printf("You can now chat. Type '/disconnect' or '/quit'.\n> ");
                        fflush(stdout);
                        sham_log("server.log", "RCV ACK FOR SYN");
                        connection_active = 1;
                    } else {
                        printf("\n[EVENT] Client disconnected.\n");
                        print_listening(port, is_chat_mode, loss_rate);
                        sham_log("server.log", "RCV ACK FOR FIN");
                        memset(output_filename, 0, sizeof(output_filename));
                        connection_active = 0;
                    }
                } else if (flags & DATA_FLAG) {
                    if ((float)rand() / RAND_MAX < loss_rate) {
                        sham_log("server.log", "DROP DATA SEQ=%u", seq_num);
                        continue;
                    }
                    sham_log("server.log", "RCV DATA SEQ=%u LEN=%zu", seq_num, strlen(packet.payload));
                    if (seq_num == expected_seq_num) {
                        if (is_chat_mode) {
                            printf("\rClient: %s> ", packet.payload);
                            fflush(stdout);
                        } else {
                            if (strlen(output_filename) == 0) {
                                strncpy(output_filename, packet.payload, sizeof(output_filename) - 1);
                            } else {
                                FILE *file = fopen(output_filename, "ab");
                                if (file) {
                                    fwrite(packet.payload, 1, strlen(packet.payload), file);
                                    fclose(file);
                                }
                            }
                        }
                        expected_seq_num += strlen(packet.payload);
                    }
                    send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, 0, expected_seq_num, ACK_FLAG, 8192, NULL);
                    sham_log("server.log", "SND ACK=%u WIN=8192", expected_seq_num);
                } else if (flags & FIN_FLAG) {
                    printf("\n[EVENT] Client initiated disconnect.\n");
                    sham_log("server.log", "RCV FIN SEQ=%u", seq_num);
                    send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, ack_num, seq_num + 1, ACK_FLAG, 0, NULL);
                    sham_log("server.log", "SND ACK FOR FIN");
                    uint32_t server_fin_seq = rand() % 1000;
                    send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, server_fin_seq, 0, FIN_FLAG, 0, NULL);
                    sham_log("server.log", "SND FIN SEQ=%u", server_fin_seq);
                    if (!is_chat_mode && strlen(output_filename) > 0) {
                        calculate_and_print_md5(output_filename);
                    }
                }
            }
        }

        if (is_chat_mode && FD_ISSET(STDIN_FILENO, &read_fds)) {
            char buffer[PAYLOAD_SIZE];
            if (fgets(buffer, PAYLOAD_SIZE, stdin) != NULL) {
                if (strncmp(buffer, "/quit", 5) == 0) {
                    printf("[COMMAND] Initiating shutdown.\n");
                    if (connection_active) {
                        send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, 0, 0, FIN_FLAG, 0, NULL);
                    }
                    break;
                }
                if (strncmp(buffer, "/disconnect", 11) == 0) {
                    if(connection_active) {
                        printf("[COMMAND] Disconnecting client.\n");
                        send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, 0, 0, FIN_FLAG, 0, NULL);
                    } else {
                        printf("[INFO] No active connection to disconnect.\n> ");
                        fflush(stdout);
                    }
                } else if (connection_active) {
                    send_packet(sockfd, (struct sockaddr*)&client_addr, client_len, 0, 0, DATA_FLAG, 0, buffer);
                    printf("> ");
                    fflush(stdout);
                }
            }
        }
    }
    
    printf("\n[INFO] Server shutting down.\n");
    close(sockfd);
    return 0;
}