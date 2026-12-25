# socket-http-server

ソケットから HTTP サーバを作り，複数クライアントの扱い方による性能の違いを比べたものである．
HTTP のライブラリやフレームワークは使っていない．

- `c/`: C 版．fork，スレッド，select の 3 方式と，Digest 認証付きのスレッド版
- `go/`: Go 版．`net/http` を使わず TCP から HTTP/1.1 を実装した（Keep-Alive，ルーティング，静的ファイル配信，JSON の API）．詳しくは [go/README.md](go/README.md)
- `bench/`: ベンチマーク．同時に接続するクライアント数を変えて，すべてのリクエストが終わるまでの時間を測る

## 使い方

```bash
make -C c                  # fork_server thread_server select_server digest_server
cd 配信したいディレクトリ    # その下の html/ を配信する
/path/to/c/thread_server 10084
curl http://localhost:10084/index.html
```

Go 版は `cd go && go run . 8080` で起動し，`static/` 以下を `/static/` で配信する．

Digest 認証付きの版（`digest_server`）はユーザ名 `admin`，パスワード `password` で入れる．

```bash
curl --digest -u admin:password http://localhost:10085/index.html
```

## ベンチマーク

```bash
bench/run.sh                 # bench/results/*.csv を作る
python bench/plot.py         # グラフを作る（matplotlib, pandas が必要）
```

条件

- WSL2（16 コア，メモリ 8GB），クライアントとサーバは同じマシンで 127.0.0.1 に接続
- 50KB のファイル 100 個をランダムに 1 つずつ取得する．1 接続 1 リクエスト（HTTP/1.0）
- 各クライアント数で 5 回測った平均．塗りつぶしは ±1 標準偏差

![throughput](bench/results/throughput.png)

| 同時クライアント数 | fork | thread | select | go |
|---:|---:|---:|---:|---:|
| 1 | 1054 | 1139 | 1439 | 1359 |
| 10 | 4679 | 5735 | 2693 | 6063 |
| 100 | 5874 | 11923 | 2379 | 11494 |
| 1000 | 5285 | 12916 | 3401 | 12430 |
| 2000 | 6238 | 12687 | 3589 | 12262 |

単位は req/s である．エラー率はどの条件でもほぼ 0（最大 0.04%）だった．

- スレッド版と Go 版（goroutine）がもっとも速く，約 1.2〜1.3 万 req/s で頭打ちになった．
- fork 版は接続ごとにプロセスを作るので，スレッド版の半分ほどになった．
- select 版は 1 つのスレッドで全接続を見ている．1 つの接続の送受信が終わるまで他の接続を待たせるので，クライアントを増やしても伸びなかった．
- select は `FD_SETSIZE`（1024）以上のファイルディスクリプタを扱えないので，それを超える接続は切っている．

## 構成

```
c/http.c           リクエスト行の解析，ファイルの確認，応答（3 方式で共通）
c/fork_server.c    接続ごとに fork
c/thread_server.c  接続ごとにスレッド
c/select_server.c  select で複数の接続を 1 スレッドで扱う
c/digest_server.c  Digest 認証付きのスレッド版（c/digest.c）
c/sock.c           待ち受け・接続のソケット処理
go/                Go 版
bench/bench.c      ベンチマーク（クライアント数だけスレッドを作って同時に GET する）
bench/run.sh       全サーバを順に起動して計測する
bench/plot.py      グラフを作る
```

## 担当範囲

C 版の HTTP 処理の土台（リクエスト行の解析，ファイル送信）とベンチマークの土台は，既存のサンプルコードをもとにしている．
複数クライアント対応（fork，スレッド，select），Digest 認証，計測とグラフ化，Go 版は自分で作成した．
