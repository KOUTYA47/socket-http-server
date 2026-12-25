#include "../c/common.h"
#include "../c/sock.h"
#include <time.h>
#include <sys/resource.h>

const char *base_path = "";
char g_hostname[256];
int g_port;
pthread_mutex_t g_mutex;
int g_error_count;

void randamize_array(int arr[], int size);
void update_rlimit(int resource, rlim_t new_soft);
void *bench_eval_thread(void *param);
void bench_session_error();

int main(int argc, char **argv)
{

    if (argc != 4 && argc != 5)
    {
        printf("usage: %s [ip address] [port] [# of clients] [path prefix]\n", argv[0]);
        exit(-1);
    }
    snprintf(g_hostname, sizeof(g_hostname), "%s", argv[1]);
    g_port = atoi(argv[2]);
    int th_num = atoi(argv[3]);
    if (argc == 5)
    {
        base_path = argv[4]; // 例: Go 版は "/static"
    }

    int fileid_arr_size = 100;
    int fileid_arr[fileid_arr_size];
    for (int i = 0; i < fileid_arr_size; i++)
    {
        fileid_arr[i] = i;
    }
    randamize_array(fileid_arr, fileid_arr_size);

    // set resource to unlimited
    update_rlimit(RLIMIT_STACK, (int)RLIM_INFINITY);

    g_error_count = 0;
    pthread_mutex_init(&g_mutex, NULL);
    pthread_t *th = malloc(sizeof(pthread_t) * th_num);
    // --- 追加: スレッド属性設定 ---
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    // 128 KiB スタックにする（必要なら調整）
    pthread_attr_setstacksize(&attr, 128 * 1024);

    // open-files / thread 上限も余裕を見る
    update_rlimit(RLIMIT_NOFILE, 100000);
    update_rlimit(RLIMIT_NPROC, 100000);
    struct timespec ts_start;
    struct timespec ts_end;
    clock_gettime(CLOCK_MONOTONIC, &ts_start);

    for (int i = 0; i < th_num; i++)
    {
        int *pfileid = malloc(sizeof(int));
        *pfileid = fileid_arr[i % fileid_arr_size];
        // pthread_create(&th[i], NULL, bench_eval_thread, pfileid);
        int rc = pthread_create(&th[i], &attr, bench_eval_thread, pfileid);
        if (rc != 0)
        {
            fprintf(stderr, "pthread_create failed (%s)\n", strerror(rc));
            exit(1);
        }
    }

    for (int i = 0; i < th_num; i++)
    {
        pthread_join(th[i], NULL);
    }
    pthread_attr_destroy(&attr);
    clock_gettime(CLOCK_MONOTONIC, &ts_end);
    time_t diffsec = difftime(ts_end.tv_sec, ts_start.tv_sec);
    long diffnanosec = ts_end.tv_nsec - ts_start.tv_nsec;
    double total_time = diffsec + diffnanosec * 1e-9;

    // printf("total time is %10.10f\n", total_time);
    // printf("session error ratio is %1.3f\n",
    //        (double)g_error_count / (double)th_num);
    printf("%10.10f,%1.3f\n", total_time, (double)g_error_count / (double)th_num);

    free(th);
}

void randamize_array(int arr[], int size)
{
    srand(time(NULL));
    for (int i = 0; i < size; i++)
    {
        int temp = arr[i];
        int r = rand() % size;
        arr[i] = arr[r];
        arr[r] = temp;
    }
}
void update_rlimit(int resource, rlim_t new_soft)
{
    struct rlimit rl;
    if (getrlimit(resource, &rl) == -1)
    {
        perror("getrlimit");
        exit(1);
    }
    if (new_soft > rl.rlim_max) // ハードを越えない
        new_soft = rl.rlim_max;
    rl.rlim_cur = new_soft; // ソフトだけ変更
    if (setrlimit(resource, &rl) == -1)
    {
        perror("setrlimit (soft)"); // ここは一般ユーザでも成功する
        exit(1);
    }
}
void *bench_eval_thread(void *param)
{
    int sock;
    int *pfileid;
    int fileid;
    char command[1024];
    char buf[2048];
    int total;
    int ret;

    pfileid = (int *)param;
    fileid = *pfileid;
    free(pfileid);
    pthread_mutex_lock(&g_mutex);
    sock = tcp_connect(g_hostname, g_port);
    pthread_mutex_unlock(&g_mutex);
    if (sock < 0)
    {
        printf("sock error\n");
        bench_session_error();
        pthread_exit(NULL);
    }

    sprintf(command, "GET %s/%03d.jpg HTTP/1.0\r\n\r\n", base_path, fileid);
    ret = send(sock, command, strlen(command), 0);
    if (ret < 0)
    {
        printf("[client][tid=%lu] connect %s:%d failed errno=%d (%s)\n",
               pthread_self(), g_hostname, g_port, errno, strerror(errno));
        bench_session_error();
        pthread_exit(NULL);
    }

    total = 0;
    ret = recv(sock, buf, sizeof(buf) - 1, 0);
    buf[ret > 0 ? ret : 0] = '\0'; // strcpy できるように終端する

    char res_buf[2048];
    strcpy(res_buf, buf);
    char *res_code = strtok(res_buf, " ");
    res_code = strtok(NULL, " ");

    while (ret > 0)
    {
        total += ret;
        ret = recv(sock, buf, 2048, 0);
    }
    fprintf(stderr, "GET %s/%03d.jpg HTTP/1.0", base_path, fileid);
    fprintf(stderr, " -> Response Code: %s: Recieved Size: %d bytes\n", res_code, total);
    // 200 が返ってこなかったものも失敗として数える
    if (res_code == NULL || strcmp(res_code, "200") != 0)
    {
        bench_session_error();
    }

    close(sock);
    pthread_exit(NULL);
}

void bench_session_error()
{
    pthread_mutex_lock(&g_mutex);
    g_error_count++;
    pthread_mutex_unlock(&g_mutex);

    return;
}