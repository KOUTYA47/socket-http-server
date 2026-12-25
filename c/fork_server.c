#include "common.h"
#include "sock.h"
#include "http.h"

/**
 * @brief 子プロセス終了シグナルハンドラ (SIGCHLD)
 * @param　sig
 */
void sigChldHandler(int sig);

/**
 * @brief 子プロセスの状態を表示する
 * @param pid プロセスID
 * @param status　ステータス情報
 */
void printChildProcessStatus(pid_t pid, int status);
void acceptLoop(int sock);

void acceptLoop(int sock)
{
    // 子プロセス終了時のシグナルハンドラを指定
    struct sigaction sa;
    sigaction(SIGCHLD, NULL, &sa);
    sa.sa_handler = sigChldHandler;
    sa.sa_flags = SA_NODEFER;
    sigaction(SIGCHLD, &sa, NULL);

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

            // プロセス生成
            pid_t pid = fork();
            if (pid == -1)
            {
                perror("fork");
                close(acc);
            }
            else if (pid == 0)
            {
                // 子プロセス
                close(sock); // サーバソケットクローズ
                http_session(acc);
                close(acc); // アクセプトソケットクローズ
                _exit(0);
            }
            else
            {
                // 親プロセス
                close(acc); // アクセプトソケットクローズ
            }

            // 子プロセスの終了処理
            int status = -1;
            while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
            {
                printChildProcessStatus(pid, status);
            }
        }
    }
}

void sigChldHandler(int sig)
{
    int status = -1;
    pid_t pid = wait(&status);
    printChildProcessStatus(pid, status);
}

void printChildProcessStatus(pid_t pid, int status)
{
    fprintf(stderr, "sig_chld_handler:wait:pid=%d,status=%d\n", pid, status);
    fprintf(stderr, "  WIFEXITED:%d,WEXITSTATUS:%d,WIFSIGNALED:%d,"
                    "WTERMSIG:%d,WIFSTOPPED:%d,WSTOPSIG:%d\n",
            WIFEXITED(status),
            WEXITSTATUS(status), WIFSIGNALED(status), WTERMSIG(status),
            WIFSTOPPED(status),
            WSTOPSIG(status));
}

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : 10084;
    int ssocket = tcp_listen(port);
    if (ssocket == -1)
    {
        perror("listen failed");
        exit(EXIT_FAILURE);
    }
    fprintf(stderr, "ready for accept\n");

    acceptLoop(ssocket);
    close(ssocket);

    return 0;
}
