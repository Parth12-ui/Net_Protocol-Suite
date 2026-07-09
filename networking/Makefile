# Compiler to use
CC = gcc

# Get the OpenSSL path from Homebrew
# The 'shell' command runs 'brew --prefix openssl' and saves the output
OPENSSL_PREFIX = $(shell brew --prefix openssl)

# C flags for warnings, debugging, and the OpenSSL include path
CFLAGS = -Wall -g -I$(OPENSSL_PREFIX)/include

# Linker flags for the OpenSSL library path
LDFLAGS = -L$(OPENSSL_PREFIX)/lib

# Libraries to link. -lcrypto is for the crypto functions.
LIBS = -lcrypto

# Main targets: 'all' is the default and builds both programs.
all: server client

# Target to compile the server executable
server: server.c sham.h
	$(CC) $(CFLAGS) -o server server.c $(LDFLAGS) $(LIBS)

# Target to compile the client executable
client: client.c sham.h
	$(CC) $(CFLAGS) -o client client.c $(LDFLAGS) $(LIBS)

# Clean target to remove all compiled binaries and log files
clean:
	rm -f server client server.log client.log