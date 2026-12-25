package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"io"
	"net/url"
	"strconv"
	"strings"
)

// Request はパース済みのHTTPリクエストを表す。
// net/httpを使わず、生のTCPストリームからリクエストライン・ヘッダ・ボディを手動で解析する。
type Request struct {
	Method  string            // GET, POST, PUT, DELETE 等
	Path    string            // リクエストパス（例: /users）
	Version string            // HTTP/1.1 等
	Headers map[string]string // ヘッダ（キーは正規化済み）
	Body    []byte            // リクエストボディ（Content-Lengthに基づく）
}

// ParseRequest はbufio.Readerからリクエストライン、ヘッダ、ボディを順に読み取り
// Request構造体を組み立てる。EOFの場合は io.EOF を返す。
func ParseRequest(reader *bufio.Reader) (*Request, error) {
	// --- Step 2: リクエストラインのパース ---
	// HTTP/1.1のリクエストラインは "METHOD /path HTTP/1.1\r\n" の形式。
	// \r\n（CRLF）で区切られた1行をまず読み取る。
	requestLine, err := readLine(reader)
	if err != nil {
		return nil, err
	}
	if requestLine == "" {
		return nil, io.EOF
	}

	parts := strings.SplitN(requestLine, " ", 3)
	if len(parts) != 3 {
		return nil, fmt.Errorf("malformed request line: %q", requestLine)
	}

	req := &Request{
		Method:  parts[0],
		Path:    parts[1],
		Version: parts[2],
		Headers: make(map[string]string),
	}

	// --- Step 3: ヘッダのパース ---
	// ヘッダは "Key: Value\r\n" が連続し、空行（\r\n のみ）で終了する。
	// HTTPヘッダ名は大文字小文字を区別しないため、正規化して格納する。
	for {
		line, err := readLine(reader)
		if err != nil {
			return nil, fmt.Errorf("error reading header: %w", err)
		}
		// 空行 = ヘッダ部の終了
		if line == "" {
			break
		}
		colonIdx := strings.Index(line, ":")
		if colonIdx < 0 {
			continue // 不正なヘッダ行はスキップ
		}
		key := canonicalHeaderKey(line[:colonIdx])
		value := strings.TrimSpace(line[colonIdx+1:])
		req.Headers[key] = value
	}

	// --- Step 8: リクエストボディのパース ---
	// Content-Lengthヘッダがあればその分だけボディを読み取る。
	// ボディを読まないと、Keep-Alive時に次のリクエストと混ざってしまう。
	if cl, ok := req.Headers["Content-Length"]; ok {
		length, err := strconv.Atoi(cl)
		if err != nil {
			return nil, fmt.Errorf("invalid Content-Length: %q", cl)
		}
		if length > 0 {
			body := make([]byte, length)
			_, err := io.ReadFull(reader, body)
			if err != nil {
				return nil, fmt.Errorf("error reading body: %w", err)
			}
			req.Body = body
		}
	}

	return req, nil
}

// FormValues は application/x-www-form-urlencoded 形式のボディをパースして返す。
func (r *Request) FormValues() (url.Values, error) {
	return url.ParseQuery(string(r.Body))
}

// JSONBody はapplication/json形式のボディを指定した構造体にデコードする。
func (r *Request) JSONBody(v interface{}) error {
	return json.Unmarshal(r.Body, v)
}

// readLine は \r\n（CRLF）区切りで1行を読み取るヘルパー。
// bufio.Reader.ReadString('\n')を使い、末尾の\r\nを除去する。
func readLine(reader *bufio.Reader) (string, error) {
	line, err := reader.ReadString('\n')
	if err != nil {
		return "", err
	}
	// \r\n を除去
	line = strings.TrimRight(line, "\r\n")
	return line, nil
}

// canonicalHeaderKey はヘッダキーを正規化する。
// 例: "content-type" → "Content-Type"
// HTTPヘッダ名はcase-insensitiveだが、格納時は統一した形式にする。
func canonicalHeaderKey(s string) string {
	s = strings.TrimSpace(s)
	parts := strings.Split(strings.ToLower(s), "-")
	for i, p := range parts {
		if len(p) > 0 {
			parts[i] = strings.ToUpper(p[:1]) + p[1:]
		}
	}
	return strings.Join(parts, "-")
}
