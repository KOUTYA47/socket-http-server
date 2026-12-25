#include "common.h"
#include "sock.h"
#include "http.h"

void *thread_func(void *arg);
void acceptLoop(int sock);
bool start(int portNum);

void *thread_func(void *arg)
{
  int *accP = (int *)arg;
  int acc = *accP;
  free(accP);

  pthread_detach(pthread_self());

  http_session(acc);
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
  start(argc > 1 ? atoi(argv[1]) : 10084);
  return 0;
}
