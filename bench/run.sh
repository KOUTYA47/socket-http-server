#!/usr/bin/env bash
# C 版（fork / thread / select）と Go 版を同じ条件で計測する．
# 結果は bench/results/<サーバ名>.csv に Run,Iterations,total_time,error_rate の形で出す．
set -euo pipefail
cd "$(dirname "$0")/.."

CLIENTS="${CLIENTS:-1 10 50 100 200 500 1000 2000}"
RUNS="${RUNS:-5}"
FILE_SIZE="${FILE_SIZE:-51200}" # 1 ファイルの大きさ（バイト）

make -s -C c fork_server thread_server select_server
(cd go && go build -o httpserver .)
gcc -O2 -std=gnu11 -pthread -o bench/bench bench/bench.c c/sock.c

# 配信するファイルは Linux 側のディレクトリに置く（/mnt 以下だとファイル読み込みが遅くなるため）
work=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$work"' EXIT
mkdir -p "$work/html"
for i in $(seq -w 0 99); do
  head -c "$FILE_SIZE" /dev/urandom > "$work/html/0$i.jpg"
done
ln -s html "$work/static" # Go 版は /static/ 以下を配信する

mkdir -p bench/results
run() { # 名前 ポート パスの接頭辞 コマンド...
  local name=$1 port=$2 prefix=$3
  shift 3
  (cd "$work" && exec "$@" "$port" > /dev/null 2>&1) &
  local pid=$!
  sleep 1
  local out="bench/results/$name.csv"
  echo "Run,Iterations,total_time,error_rate" > "$out"
  for n in $CLIENTS; do
    for run in $(seq 1 "$RUNS"); do
      line=$(./bench/bench 127.0.0.1 "$port" "$n" "$prefix" 2>/dev/null)
      echo "$run,$n,$line" >> "$out"
    done
    echo "$name: $n clients done"
  done
  kill "$pid"
  wait "$pid" 2>/dev/null || true
}

run fork   12001 "" "$PWD/c/fork_server"
run thread 12002 "" "$PWD/c/thread_server"
run select 12003 "" "$PWD/c/select_server"
run go     12004 "/static" "$PWD/go/httpserver"

echo "done: bench/results/*.csv"
