#ifndef HTTP_H
#define HTTP_H

#include <stdbool.h>

#define DOC_ROOT "html" // 配信するファイルのディレクトリ

typedef struct
{
  char cmd[64];
  char path[256];
  char real_path[512];
  char type[64];
  int code;
  int size;
} http_info_type;

// 1 つのリクエストを読んで応答する．接続が切れていたら false
bool http_session(int sock);

int http_parse_header(char *buf, int size, http_info_type *info);
void http_parse_status(char *status, http_info_type *pinfo);
void http_check_file(http_info_type *info);
void http_reply(int sock, http_info_type *info);
void http_send_404(int sock);
void http_send_file(int sock, char *filename);

#endif
