#include "common.h"
#include "http.h"

void http_parse_status(char *status, http_info_type *pinfo)
{
  char cmd[1024] = "";
  char path[1024] = "";
  // char* pext;
  int i, j;

  enum state_type
  {
    SEARCH_CMD,
    SEARCH_PATH,
    SEARCH_END
  } state;

  state = SEARCH_CMD;
  j = 0;
  for (i = 0; i < strlen(status); i++)
  {
    switch (state)
    {
    case SEARCH_CMD:
      if (status[i] == ' ')
      {
        cmd[j] = '\0';
        j = 0;
        state = SEARCH_PATH;
      }
      else if (j < sizeof(cmd) - 1)
      {
        cmd[j] = status[i];
        j++;
      }
      break;
    case SEARCH_PATH:
      if (status[i] == ' ')
      {
        path[j] = '\0';
        j = 0;
        state = SEARCH_END;
      }
      else if (j < sizeof(path) - 1)
      {
        path[j] = status[i];
        j++;
      }
      break;
    case SEARCH_END:
      // 何もしない
      break;
    }
  }

  snprintf(pinfo->cmd, sizeof(pinfo->cmd), "%s", cmd);
  snprintf(pinfo->path, sizeof(pinfo->path), "%s", path);
}

void http_check_file(http_info_type *info)
{
  struct stat s;
  int ret;
  char *pext;

  // ".." を含むパスは DOC_ROOT の外を読めてしまうので 404 にする
  if (strstr(info->path, "..") != NULL)
  {
    info->code = 404;
    return;
  }

  snprintf(info->real_path, sizeof(info->real_path), "%s%s", DOC_ROOT, info->path);
  ret = stat(info->real_path, &s);

  if (ret == 0 && (s.st_mode & S_IFMT) == S_IFDIR)
  {
    size_t n = strnlen(info->real_path, sizeof(info->real_path));
    snprintf(info->real_path + n, sizeof(info->real_path) - n, "/index.html");
  }

  ret = stat(info->real_path, &s);

  if (ret == -1)
  {
    info->code = 404;
  }
  else
  {
    info->code = 200;
    info->size = (int)s.st_size;
  }

  pext = strstr(info->path, ".");
  if (pext != NULL && strcmp(pext, ".html") == 0)
  {
    strcpy(info->type, "text/html");
  }
  else if (pext != NULL && strcmp(pext, ".jpg") == 0)
  {
    strcpy(info->type, "image/jpeg");
  }
  else
  {
    strcpy(info->type, "text/plain");
  }
}

int http_parse_header(char *buf, int size, http_info_type *info)
{
  char status[1024];
  int i, j;

  enum state_type
  {
    PARSE_STATUS,
    PARSE_END
  } state;

  state = PARSE_STATUS;
  j = 0;
  for (i = 0; i < size; i++)
  {
    switch (state)
    {
    case PARSE_STATUS:
      if (buf[i] == '\r')
      {
        status[j] = '\0';
        j = 0;
        state = PARSE_END;
        http_parse_status(status, info);
        http_check_file(info);
      }
      else if (j < sizeof(status) - 1)
      {
        status[j] = buf[i];
        j++;
      }
      break;

    case PARSE_END:

      break;
    }

    if (state == PARSE_END)
    {
      return 1;
    }
  }

  return 0;
}

void http_send_404(int sock)
{
  char buf[16384];
  int ret;

  sprintf(buf, "HTTP/1.0 404 Not Found\r\n\r\n");
  printf("%s", buf);
  ret = send(sock, buf, strlen(buf), 0);

  if (ret < 0)
  {
    shutdown(sock, SHUT_RDWR);
  }
}

void http_send_file(int sock, char *filename)
{
  FILE *fp;
  int len;
  char buf[16384];

  fp = fopen(filename, "r");
  if (fp == NULL)
  {
    shutdown(sock, SHUT_RDWR);
    return;
  }

  len = fread(buf, sizeof(char), 16384, fp);
  while (len > 0)
  {
    int ret = send(sock, buf, len, 0);
    if (ret < 0)
    {
      shutdown(sock, SHUT_RDWR);
      break;
    }
    len = fread(buf, sizeof(char), 1460, fp);
  }

  fclose(fp);
}

void http_reply(int sock, http_info_type *info)
{
  char buf[16384];
  int len;
  int ret;

  if (info->code == 404)
  {
    http_send_404(sock);
    printf("404 not found %s\n", info->path);
    return;
  }

  // ファイルタイプに応じてタイムアウト時間を設定
  struct timeval tv;
  if (strcmp(info->type, "image/jpeg") == 0)
  {
    tv.tv_sec = 60; // 画像ファイルは60秒
  }
  else if (strcmp(info->type, "text/html") == 0)
  {
    tv.tv_sec = 30; // HTMLファイルは30秒
  }
  else
  {
    tv.tv_sec = 10; // その他のファイルは10秒
  }
  tv.tv_usec = 0;
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
  setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof tv);

  len = sprintf(buf, "HTTP/1.0 200 OK\r\n");
  len += sprintf(buf + len, "Content-Length: %d\r\n", info->size);
  len += sprintf(buf + len, "Content-Type: %s\r\n", info->type);
  len += sprintf(buf + len, "\r\n");

  ret = send(sock, buf, len, 0);
  if (ret < 0)
  {
    shutdown(sock, SHUT_RDWR);
    return;
  }

  http_send_file(sock, info->real_path);
}

bool http_session(int sock)
{
  char buf[2048];
  int recv_size = 0;
  http_info_type info;
  int ret = 0;

  while (recv_size < sizeof(buf) - 1)
  {
    int size = recv(sock, buf + recv_size, sizeof(buf) - 1 - recv_size, 0);

    if (size <= 0)
    {
      return false;
    }

    recv_size += size;
    buf[recv_size] = '\0'; // null終端

    // HTTPヘッダ終端（空行）まで受け取ったか確認
    if (strstr(buf, "\r\n\r\n"))
    {
      ret = http_parse_header(buf, recv_size, &info);
      break;
    }
  }

  if (ret == 1)
  {
    http_reply(sock, &info);
  }

  return true;
}
