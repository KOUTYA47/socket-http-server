#ifndef SOCK_H
#define SOCK_H

// 指定したポートで待ち受けるソケットを返す（失敗時は -1）
int tcp_listen(int port);

// host:port に接続したソケットを返す（失敗時は -1）
int tcp_connect(const char *host, int port);

#endif
