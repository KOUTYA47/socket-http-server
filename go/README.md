# HTTP/1.1 Server from TCP Sockets

GoのTCPソケット（`net`パッケージ）からHTTP/1.1サーバを自作したもの。
`net/http`は一切使用せず、バイト列の読み書きからHTTPプロトコルを理解する。

## 起動方法

```bash
cd go
go run .
```

サーバが `http://localhost:8080` で起動する。

## ファイル構成

| ファイル | 役割 |
|---|---|
| `main.go` | エントリポイント。ルート登録とサーバ起動 |
| `server.go` | TCPリスナー、コネクション管理、Keep-Alive |
| `request.go` | HTTPリクエストのパース（リクエストライン、ヘッダ、ボディ） |
| `response.go` | HTTPレスポンスの構築・送信 |
| `router.go` | ルーティング（メソッド+パス → ハンドラ） |
| `handler.go` | 各種ハンドラ（Welcome、Health、Users CRUD、静的ファイル） |
| `static/` | 静的ファイル配置ディレクトリ |

## 実装ステップと学び

### Step 1: TCP接続の確立
- `net.Listen("tcp", ":8080")` でTCPリスナーを起動
- `Accept()` でクライアント接続を受け付け
- `net.Conn` の `Read()`/`Write()` で生のバイト列を読み書き
- **学び**: HTTPはTCPの上に構築されたテキストベースのプロトコル

### Step 2: リクエストラインのパース
- `GET /path HTTP/1.1\r\n` をスペース区切りで3分割
- メソッド、パス、HTTPバージョンを抽出
- **学び**: HTTPリクエストの最初の行がメソッド・パス・バージョンを持つ

### Step 3: ヘッダのパース
- `\r\n` 区切りで1行ずつ読み、`Key: Value` に分割
- 空行（`\r\n\r\n`）でヘッダ部の終了を検知
- ヘッダ名はcase-insensitiveなので正規化して格納
- **学び**: ヘッダは任意個のkey-valueペア。空行がヘッダとボディの境界

### Step 4: レスポンスの構築
- ステータスライン（`HTTP/1.1 200 OK\r\n`）
- ヘッダ群（各行 `Key: Value\r\n`）
- 空行（`\r\n`）
- ボディ
- **学び**: レスポンスもリクエストと同じテキストフォーマット

### Step 5: ルーティング
- パスとハンドラ関数のマッピング
- 一致しないパスに `404 Not Found` を返す
- **学び**: Webフレームワークのルーターが内部でやっていること

### Step 6: 静的ファイル配信
- ファイルシステムからファイルを読み込んで返す
- 拡張子に基づく `Content-Type` 判定
- パストラバーサル攻撃の防止（`..` の拒否 + `filepath.Abs` による検証）
- **学び**: Content-Typeの重要性、Webサーバのセキュリティ基礎

### Step 7: 複数HTTPメソッド対応
- GET, POST, PUT, DELETE に対応
- メソッド不一致時に `405 Method Not Allowed` を返す
- **学び**: HTTPメソッドは「意図」を表す。GET=取得、POST=作成、PUT=更新、DELETE=削除

### Step 8: リクエストボディのパース
- `Content-Length` ヘッダに基づいてボディを正確に読み取り
- JSON (`application/json`) のパース
- フォームデータ (`application/x-www-form-urlencoded`) のパース
- **学び**: Content-Lengthがないとボディの終端がわからない

### Step 9: 並行処理（goroutine）
- `go handleConnection(conn)` で各接続を並行処理
- ユーザストアに `sync.Mutex` で排他制御
- **学び**: 並行処理がないとクライアントは1つずつしか処理できない

### Step 10: Keep-Alive
- HTTP/1.1ではデフォルトでKeep-Alive有効
- 同一TCP接続で複数リクエストを処理するループ
- `conn.SetDeadline` でタイムアウト管理
- `Connection: close` で明示的に接続を閉じる
- **学び**: Keep-Aliveにより毎回のTCPハンドシェイクを省略できる

## 検証方法

```bash
# 基本確認
curl -v http://localhost:8080/

# ヘルスチェック（JSON）
curl -v http://localhost:8080/health

# 静的ファイル
curl -v http://localhost:8080/static/index.html

# ユーザ作成（POST + JSON）
curl -X POST -H "Content-Type: application/json" \
     -d '{"name":"Alice"}' http://localhost:8080/users

# ユーザ一覧
curl http://localhost:8080/users

# ユーザ更新
curl -X PUT -H "Content-Type: application/json" \
     -d '{"id":1,"name":"Bob"}' http://localhost:8080/users

# ユーザ削除
curl -X DELETE -H "Content-Type: application/json" \
     -d '{"id":1}' http://localhost:8080/users

# Keep-Aliveテスト（同一接続で2リクエスト）
curl -v --http1.1 http://localhost:8080/ http://localhost:8080/health

# 404確認
curl -v http://localhost:8080/notfound

# 405確認（/healthにPOST）
curl -v -X POST http://localhost:8080/health
```
