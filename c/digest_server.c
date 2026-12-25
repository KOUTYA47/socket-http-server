#include "common.h"
#include "sock.h"
#include "http.h"
#include "digest.h"

#define REQ_BUF 8192 /* 必要なら 16384 などに拡張 */

// Digest 認証付きのスレッド版サーバ
bool digest_session(int sock);
void *thread_func(void *arg);
void acceptLoop(int sock);
bool start(int portNum);

bool digest_session(int sock)
{
  char buf[REQ_BUF];
  int recv_size = 0;
  http_info_type info;
  bool authenticated = false;
  char *auth_header = NULL;

  puts("[server] New connection from client");

  /* ── 1. ヘッダーを最後まで読む ───────────────── */
  while (1)
  {
    int n = recv(sock, buf + recv_size, REQ_BUF - recv_size, 0);
    if (n <= 0)
    {
      perror("recv");
      return false;
    }
    recv_size += n;

    /* バッファ満杯ならエラーにする（リクエストヘッダーで 8 KiB 超は異常） */
    if (recv_size == REQ_BUF)
    {
      fputs("[server] Header too large\n", stderr);
      return false;
    }

    /* ヘッダー終端 "\r\n\r\n" を検出したら break */
    if (recv_size >= 4 &&
        memmem(buf, recv_size, "\r\n\r\n", 4) != NULL)
    {
      break;
    }
  }

  printf("[server] Received %d bytes (header complete)\n", recv_size);
  /* 先頭行 + ヘッダー全体を NUL 終端して扱いやすくする */
  buf[recv_size] = '\0';

  /* ── 2. ステータス行の解析 ───────────────────── */
  char *line_end = strstr(buf, "\r\n");
  if (!line_end)
    return false;                /* ここは起きないはず */
  *line_end = '\0';              /* ステータス行を切り出す */
  http_parse_status(buf, &info); /* GET /xxx HTTP/1.1 */

  /* ── 3. ヘッダーを 1 行ずつ走査し Authorization を探す ── */
  char *line = line_end + 2; /* 2 = strlen("\r\n") */
  while (line && *line && *(line + 1))
  { /* 空行\r\nに当たるまで */
    char *next = strstr(line, "\r\n");
    // if (next) *next = '\0';
    if (!next)
      break;

    if (strncasecmp(line, "Authorization:", 14) == 0)
    {
      auth_header = line; /* ポインタ保持 */
    }
    else
    {
      *next = '\0';
    }
    /* Connection: keep-alive 等もここで処理可 */

    line = next ? next + 2 : NULL;
  }

  /* ── 4. 認証判定 ─────────────────────────────── */
  if (auth_header)
  {
    digest_auth_t auth;
    parse_digest_auth(auth_header, &auth);
    authenticated = verify_digest_auth(&auth, info.cmd);
  }

  if (!authenticated)
  {
    send_digest_auth_challenge(sock, auth_header != NULL);
    return true; /* 401 を返して終了 */
  }

  /* ── 5. 正常応答 ─────────────────────────────── */
  http_check_file(&info);
  http_reply(sock, &info);
  return true;
}

void *thread_func(void *arg)
{
  int *accP = (int *)arg;
  int acc = *accP;
  free(accP);

  pthread_detach(pthread_self());

  digest_session(acc);
  shutdown(acc, SHUT_RDWR);
  close(acc);

  pthread_exit(NULL);
}

void acceptLoop(int sock)
{
  while (true)
  {
    struct sockaddr_storage from;
    socklen_t len = sizeof(from);
    int acc = 0;
    if ((acc = accept(sock, (struct sockaddr *)&from, &len)) == -1)
    {
      if (errno != EINTR)
      {
        perror("accept");
      }
    }
    else
    {
      // クライアントからの接続が行われた場合
      char hbuf[NI_MAXHOST];
      char sbuf[NI_MAXSERV];
      getnameinfo((struct sockaddr *)&from, len, hbuf, sizeof(hbuf),
                  sbuf, sizeof(sbuf),
                  NI_NUMERICHOST | NI_NUMERICSERV);
      fprintf(stderr, "accept:%s:%s\n", hbuf, sbuf);

      // スレッド生成
      int *param = (int *)malloc(sizeof(int));
      *param = acc;
      pthread_t th;
      if (pthread_create(&th, NULL, thread_func, param) != 0)
      {
        perror("pthread_create");
        close(acc);
      }
    }
  }
}

bool start(int portNum)
{
  int ssocket = tcp_listen(portNum);
  if (ssocket == -1)
  {
    fprintf(stderr, "server_socket(%d):error\n", portNum);
    return false;
  }
  fprintf(stderr, "ready for accept\n");

  acceptLoop(ssocket);
  close(ssocket);
  return true;
}

int main(int argc, char **argv)
{
  start(argc > 1 ? atoi(argv[1]) : 10085);
  return 0;
}
