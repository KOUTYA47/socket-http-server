#include "common.h"
#include "sock.h"
#include "http.h"

#define MAXCHILD 10000

void acceptLoop(int sock);

void acceptLoop(int sock)
{
  int childNum = 0;
  int child[MAXCHILD];
  int i = 0;
  for (i = 0; i < MAXCHILD; i++)
  {
    child[i] = -1;
  }

  while (true)
  {
    fd_set mask;
    FD_ZERO(&mask);
    FD_SET(sock, &mask);
    int width = sock + 1;
    int i = 0;
    for (i = 0; i < childNum; i++)
    {
      if (child[i] != -1)
      {
        FD_SET(child[i], &mask);
        if (width <= child[i])
        {
          width = child[i] + 1;
        }
      }
    }

    fd_set ready = mask;

    struct timeval timeout;
    timeout.tv_sec = 30; // デフォルトのタイムアウトを30秒に設定
    timeout.tv_usec = 0;

    switch (select(width, (fd_set *)&ready, NULL, NULL, &timeout))
    {
    case -1:
      perror("select");
      break;
    case 0:
      break;
    default:
      if (FD_ISSET(sock, &ready))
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
          char hbuf[NI_MAXHOST];
          char sbuf[NI_MAXSERV];
          getnameinfo((struct sockaddr *)&from, len, hbuf,
                      sizeof(hbuf), sbuf, sizeof(sbuf),
                      NI_NUMERICHOST | NI_NUMERICSERV);
          fprintf(stderr, "accept:%s:%s\n", hbuf, sbuf);

          int pos = -1;
          int i = 0;
          for (i = 0; i < childNum; i++)
          {
            if (child[i] == -1)
            {
              pos = i;
              break;
            }
          }

          if (pos == -1)
          {
            if (childNum >= MAXCHILD)
            {
              fprintf(stderr, "child is full.\n");
              close(acc);
            }
            else
            {
              pos = childNum;
              childNum = childNum + 1;
            }
          }

          // select は FD_SETSIZE（1024）以上の fd を扱えない
          if (pos != -1 && acc >= FD_SETSIZE)
          {
            fprintf(stderr, "fd %d is too large for select.\n", acc);
            close(acc);
            pos = -1;
          }

          if (pos != -1)
          {
            child[pos] = acc;
          }
        }
      }

      int i = 0;
      for (i = 0; i < childNum; i++)
      {
        if (child[i] != -1 && FD_ISSET(child[i], &ready))
        {
          // HTTP/1.0 なので 1 回応答したら閉じる（閉じないとクライアントが待ち続ける）
          http_session(child[i]);
          close(child[i]);
          child[i] = -1;
        }
      }
    }
  }
}

int main(int argc, char **argv)
{
  int sock_listen;

  sock_listen = tcp_listen(argc > 1 ? atoi(argv[1]) : 10084);
  acceptLoop(sock_listen);
  close(sock_listen);
}
