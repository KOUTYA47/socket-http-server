package main

import (
	"bufio"
	"fmt"
	"io"
	"log"
	"net"
	"strings"
	"time"
)

const (
	// KeepAliveTimeout はKeep-Alive接続のタイムアウト時間。
	// この時間内に次のリクエストが来なければ接続を閉じる。
	KeepAliveTimeout = 30 * time.Second
)

// Server はTCPソケットベースのHTTPサーバ。
type Server struct {
	Addr   string  // リッスンアドレス（例: ":8080"）
	Router *Router // ルーター
}

// ListenAndServe はTCPリスナーを起動し、接続を受け付けるループに入る。
//
// Step 1: net.Listenで生のTCPソケットを開く。
// Step 9: 各接続をgoroutineで並行処理する。
func (s *Server) ListenAndServe() error {
	listener, err := net.Listen("tcp", s.Addr)
	if err != nil {
		return fmt.Errorf("failed to listen on %s: %w", s.Addr, err)
	}
	defer listener.Close()

	log.Printf("Server listening on %s", s.Addr)

	for {
		// Accept() でクライアントからのTCP接続を待つ
		conn, err := listener.Accept()
		if err != nil {
			log.Printf("accept error: %v", err)
			continue
		}

		// Step 9: goroutineで並行処理。
		// 各クライアント接続を独立したgoroutineで処理することで、
		// 一つの遅いクライアントが他をブロックしない。
		go s.handleConnection(conn)
	}
}

// handleConnection は1つのTCP接続を処理する。
//
// Step 10: Keep-Aliveに対応し、同一接続で複数リクエストを処理する。
// HTTP/1.1ではデフォルトでKeep-Aliveが有効（Connection: closeが無い限り）。
func (s *Server) handleConnection(conn net.Conn) {
	defer conn.Close()
	remoteAddr := conn.RemoteAddr().String()
	log.Printf("[%s] connection opened", remoteAddr)
	defer log.Printf("[%s] connection closed", remoteAddr)

	reader := bufio.NewReader(conn)

	for {
		// Keep-Alive: 次のリクエストを待つためのタイムアウトを設定。
		// タイムアウトすると Read がエラーを返し、接続を閉じる。
		conn.SetDeadline(time.Now().Add(KeepAliveTimeout))

		// リクエストのパース
		req, err := ParseRequest(reader)
		if err != nil {
			if err == io.EOF {
				return // クライアントが接続を閉じた
			}
			// タイムアウトの場合も接続を閉じる
			if netErr, ok := err.(net.Error); ok && netErr.Timeout() {
				log.Printf("[%s] connection timed out", remoteAddr)
				return
			}
			log.Printf("[%s] parse error: %v", remoteAddr, err)
			resp := ResponseBadRequest("malformed request")
			resp.Send(conn)
			return
		}

		log.Printf("[%s] %s %s %s", remoteAddr, req.Method, req.Path, req.Version)

		// ルーターでディスパッチ
		resp := s.Router.Dispatch(req)

		// Connection ヘッダの処理
		keepAlive := shouldKeepAlive(req)
		if keepAlive {
			resp.Headers["Connection"] = "keep-alive"
		} else {
			resp.Headers["Connection"] = "close"
		}

		// レスポンス送信
		if err := resp.Send(conn); err != nil {
			log.Printf("[%s] write error: %v", remoteAddr, err)
			return
		}

		// Connection: close の場合は接続を閉じる
		if !keepAlive {
			return
		}

		// Keep-Aliveの場合はループを継続し、次のリクエストを待つ
	}
}

// shouldKeepAlive はリクエストがKeep-Aliveを要求しているかを判定する。
// HTTP/1.1ではデフォルトでKeep-Alive（Connection: closeが無い限り）。
// HTTP/1.0ではデフォルトでclose（Connection: keep-aliveが明示されない限り）。
func shouldKeepAlive(req *Request) bool {
	conn := strings.ToLower(req.Headers["Connection"])
	if conn == "close" {
		return false
	}
	if req.Version == "HTTP/1.0" {
		return conn == "keep-alive"
	}
	// HTTP/1.1 はデフォルトで keep-alive
	return true
}
