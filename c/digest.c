#include "digest.h"
#include <openssl/md5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <pthread.h>

// グローバル変数としてnonceを保持
static char current_nonce[33] = {0};
static time_t nonce_time = 0;
static pthread_mutex_t nonce_mutex = PTHREAD_MUTEX_INITIALIZER;

// 関数の前方宣言

// nonceの更新関数
static void ensure_nonce(void)
{
    time_t now = time(NULL);
    pthread_mutex_lock(&nonce_mutex);
    if (current_nonce[0] == '\0' || now - nonce_time >= NONCE_LIFETIME)
    {
        generate_nonce(current_nonce);
        nonce_time = now;
    }
    pthread_mutex_unlock(&nonce_mutex);
}

// 認証チャレンジ送信関数
void send_digest_auth_challenge(int sock, bool stale)
{
    ensure_nonce();

    char header[1024];
    snprintf(header, sizeof(header),
             "HTTP/1.1 401 Unauthorized\r\n"
             "WWW-Authenticate: Digest realm=\"%s\", "
             "qop=\"auth\", nonce=\"%s\", opaque=\"%s\", stale=%s\r\n"
             "Content-Length: 0\r\n"
             "Connection: close\r\n\r\n",
             REALM, current_nonce, current_nonce, stale ? "true" : "false");

    send(sock, header, strlen(header), 0);
}

// 認証検証関数
bool verify_digest_auth(const digest_auth_t *auth, const char *method)
{
    pthread_mutex_lock(&nonce_mutex);
    bool result = false;

    // nonceの検証
    if (strcmp(auth->nonce, current_nonce) != 0)
    {
        pthread_mutex_unlock(&nonce_mutex);
        //  send_digest_auth_challenge(sock, /*stale=*/true);
        return false;
    }

    // 既存の認証ロジック
    char ha1[33], ha2[33], response[33];
    unsigned char hash[MD5_DIGEST_LENGTH];
    MD5_CTX md5;
    char temp[1024];

    printf("[auth] Verifying authentication for user: %s\n", auth->username);
    printf("[auth] Expected username: %s\n", USERNAME);
    printf("[auth] Expected realm: %s\n", REALM);
    printf("[auth] Client realm: %s\n", auth->realm);
    printf("[auth] Nonce: %s\n", auth->nonce);
    printf("[auth] NC: %s\n", auth->nc);
    printf("[auth] CNonce: %s\n", auth->cnonce);
    printf("[auth] QOP: %s\n", auth->qop);

    // クライアントから送られてきた値の検証
    if (strlen(auth->nonce) == 0 || strlen(auth->nc) == 0 || strlen(auth->cnonce) == 0)
    {
        printf("[auth] Error: Missing required authentication parameters\n");
        pthread_mutex_unlock(&nonce_mutex);
        return false;
    }

    // HA1 = MD5(username:realm:password)
    snprintf(temp, sizeof(temp), "%s:%s:%s", auth->username, auth->realm, PASSWORD);
    printf("[auth] HA1 input: %s\n", temp);
    MD5_Init(&md5);
    MD5_Update(&md5, temp, strlen(temp));
    MD5_Final(hash, &md5);
    for (int i = 0; i < MD5_DIGEST_LENGTH; i++)
    {
        sprintf(ha1 + (i * 2), "%02x", hash[i]);
    }
    ha1[32] = '\0';

    // HA2 = MD5(method:uri)
    snprintf(temp, sizeof(temp), "GET:%s", auth->uri);
    printf("[auth] HA2 input: %s\n", temp);
    MD5_Init(&md5);
    MD5_Update(&md5, temp, strlen(temp));
    MD5_Final(hash, &md5);
    for (int i = 0; i < MD5_DIGEST_LENGTH; i++)
    {
        sprintf(ha2 + (i * 2), "%02x", hash[i]);
    }
    ha2[32] = '\0';

    // response = MD5(HA1:nonce:nc:cnonce:qop:HA2)
    snprintf(temp, sizeof(temp), "%s:%s:%s:%s:%s:%s",
             ha1, auth->nonce, auth->nc, auth->cnonce, auth->qop, ha2);
    printf("[auth] Response input: %s\n", temp);
    MD5_Init(&md5);
    MD5_Update(&md5, temp, strlen(temp));
    MD5_Final(hash, &md5);
    for (int i = 0; i < MD5_DIGEST_LENGTH; i++)
    {
        sprintf(response + (i * 2), "%02x", hash[i]);
    }
    response[32] = '\0';

    printf("[auth] HA1: %s\n", ha1);
    printf("[auth] HA2: %s\n", ha2);
    printf("[auth] Calculated response: %s\n", response);
    printf("[auth] Client response: %s\n", auth->response);

    result = strcmp(response, auth->response) == 0;
    printf("[auth] Authentication %s\n", result ? "successful" : "failed");

    pthread_mutex_unlock(&nonce_mutex);
    return result;
}

// nonce生成関数
void generate_nonce(char *nonce)
{
    unsigned char random[16];
    char timestamp[32];
    time_t now = time(NULL);

    // ランダムな値を生成
    for (int i = 0; i < 16; i++)
    {
        random[i] = rand() % 256;
    }

    // タイムスタンプを文字列に変換
    snprintf(timestamp, sizeof(timestamp), "%ld", now);

    // MD5ハッシュを計算
    unsigned char hash[MD5_DIGEST_LENGTH];
    MD5_CTX md5;
    MD5_Init(&md5);
    MD5_Update(&md5, random, 16);
    MD5_Update(&md5, timestamp, strlen(timestamp));
    MD5_Final(hash, &md5);

    // 16進数文字列に変換
    for (int i = 0; i < MD5_DIGEST_LENGTH; i++)
    {
        sprintf(nonce + (i * 2), "%02x", hash[i]);
    }
    nonce[MD5_DIGEST_LENGTH * 2] = '\0';

    printf("[auth] Generated nonce: %s\n", nonce);
}

// 認証ヘッダー解析関数
void parse_digest_auth(const char *auth_header, digest_auth_t *auth)
{
    char *ptr = strstr(auth_header, "Digest ");
    if (!ptr)
    {
        printf("[auth] No Digest authentication header found\n");
        return;
    }

    // Authorizationヘッダーの終わりを探す
    char *end = strstr(ptr, "\r\n");
    if (!end)
    {
        printf("[auth] Invalid Authorization header format\n");
        return;
    }

    // 一時バッファにコピー
    char temp[1024];
    size_t len = end - ptr;
    if (len >= sizeof(temp))
    {
        printf("[auth] Authorization header too long\n");
        return;
    }
    strncpy(temp, ptr, len);
    temp[len] = '\0';

    printf("[auth] Parsing authentication header: %s\n", temp);

    // "Digest "をスキップ
    ptr = temp + 7;

    // 構造体を初期化
    memset(auth, 0, sizeof(digest_auth_t));

    // 各パラメータを解析
    char *token = strtok(ptr, ",");
    while (token)
    {
        // 空白を削除
        while (*token == ' ')
            token++;

        char *value = strchr(token, '=');
        if (value)
        {
            *value = '\0';
            value++;
            // 引用符を削除
            if (*value == '"')
            {
                value++;
                char *end = strchr(value, '"');
                if (end)
                {
                    *end = '\0';
                }
            }

            printf("[auth] Found parameter: %s = %s\n", token, value);

            // 値を保存
            if (strcmp(token, "username") == 0)
                strncpy(auth->username, value, sizeof(auth->username) - 1);
            else if (strcmp(token, "realm") == 0)
                strncpy(auth->realm, value, sizeof(auth->realm) - 1);
            else if (strcmp(token, "nonce") == 0)
                strncpy(auth->nonce, value, sizeof(auth->nonce) - 1);
            else if (strcmp(token, "uri") == 0)
                strncpy(auth->uri, value, sizeof(auth->uri) - 1);
            else if (strcmp(token, "response") == 0)
                strncpy(auth->response, value, sizeof(auth->response) - 1);
            else if (strcmp(token, "qop") == 0)
                strncpy(auth->qop, value, sizeof(auth->qop) - 1);
            else if (strcmp(token, "nc") == 0)
                strncpy(auth->nc, value, sizeof(auth->nc) - 1);
            else if (strcmp(token, "cnonce") == 0)
                strncpy(auth->cnonce, value, sizeof(auth->cnonce) - 1);
        }
        token = strtok(NULL, ",");
    }

    printf("[auth] Parsed values:\n");
    printf("[auth] username: %s\n", auth->username);
    printf("[auth] realm: %s\n", auth->realm);
    printf("[auth] nonce: %s\n", auth->nonce);
    printf("[auth] uri: %s\n", auth->uri);
    printf("[auth] response: %s\n", auth->response);
    printf("[auth] qop: %s\n", auth->qop);
    printf("[auth] nc: %s\n", auth->nc);
    printf("[auth] cnonce: %s\n", auth->cnonce);
}