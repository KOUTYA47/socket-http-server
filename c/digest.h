#ifndef DIGEST_H
#define DIGEST_H

#include <stdbool.h>
#include <time.h>
#include <sys/socket.h>

/* ── サーバ設定 ────────────────────────────── */
#define REALM "Secure Area"
#define USERNAME "admin"
#define PASSWORD "password"
#define NONCE_LIFETIME 30 /* 秒（5 分） */

/* ── 構造体 ──────────────────────────────── */
typedef struct
{
    char username[64];
    char realm[64];
    char nonce[64];
    char uri[256];
    char response[64];
    char qop[16];
    char nc[16];
    char cnonce[64];
} digest_auth_t;

/* ── 公開 API ─────────────────────────────── */
void generate_nonce(char *nonce);

/* ── 認証ヘッダー解析と検証 ── */
void parse_digest_auth(const char *auth_header, digest_auth_t *auth);

/*  method は "GET"／"POST" など（HA2 計算用）
 *  uri     は Request-URI（必要なら parse した auth->uri をそのまま渡す）
 *  戻り値: 認証 OK なら true
 */
bool verify_digest_auth(const digest_auth_t *auth,
                        const char *method);

/* ── 401 応答 ──
 * stale = true で再発行時の stale=true チャレンジを送る
 */
void send_digest_auth_challenge(int sock, bool stale);

/* ── nonce 管理 ──
 *   - 有効期限を過ぎたら自動的に再生成
 *   - 外部から呼ぶのは send_* と verify_* だけで十分だが、
 *     テスト／ログ用に expose しておく
 */
const char *get_current_nonce(void);

#endif /* DIGEST_H */
