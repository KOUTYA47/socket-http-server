CC      = gcc
CFLAGS  = -Wall -O2 -std=gnu11 -pthread
# digest.c は OpenSSL の MD5_* を使っている（OpenSSL 3 で非推奨）
DIGEST_CFLAGS = -Wno-deprecated-declarations

SERVERS = fork_server thread_server select_server digest_server
COMMON  = http.c sock.c

all: $(SERVERS)

fork_server: fork_server.c $(COMMON)
	$(CC) $(CFLAGS) -o $@ $^

thread_server: thread_server.c $(COMMON)
	$(CC) $(CFLAGS) -o $@ $^

select_server: select_server.c $(COMMON)
	$(CC) $(CFLAGS) -o $@ $^

digest_server: digest_server.c digest.c $(COMMON)
	$(CC) $(CFLAGS) $(DIGEST_CFLAGS) -o $@ $^ -lcrypto

clean:
	rm -f $(SERVERS)

.PHONY: all clean
