package main

import (
	"fmt"
	"io"
	"time"
)

// Response はHTTPレスポンスを組み立てるための構造体。
// ステータスライン + ヘッダ + ボディをバイト列に変換してTCPコネクションに書き込む。
type Response struct {
	StatusCode int               // 200, 404, 405 等
	StatusText string            // "OK", "Not Found" 等
	Headers    map[string]string // レスポンスヘッダ
	Body       []byte            // レスポンスボディ
}

// NewResponse は指定ステータスコードで新しいResponseを生成する。
// Dateヘッダは自動で付与される（RFC 7231準拠）。
func NewResponse(statusCode int, statusText string) *Response {
	return &Response{
		StatusCode: statusCode,
		StatusText: statusText,
		Headers:    make(map[string]string),
	}
}

// SetBody はレスポンスボディをセットし、Content-Lengthも自動設定する。
func (r *Response) SetBody(contentType string, body []byte) {
	r.Body = body
	r.Headers["Content-Type"] = contentType
	r.Headers["Content-Length"] = fmt.Sprintf("%d", len(body))
}

// Send はHTTPレスポンスをワイヤフォーマットに変換してWriterに書き込む。
//
// レスポンスの構造:
//
//	HTTP/1.1 200 OK\r\n        ← ステータスライン
//	Content-Type: text/html\r\n ← ヘッダ群
//	Content-Length: 13\r\n
//	\r\n                        ← 空行（ヘッダ終了）
//	Hello, World!              ← ボディ
func (r *Response) Send(w io.Writer) error {
	// Dateヘッダを付与（レスポンス生成時刻）
	if _, ok := r.Headers["Date"]; !ok {
		r.Headers["Date"] = time.Now().UTC().Format(time.RFC1123)
	}

	// ステータスライン
	line := fmt.Sprintf("HTTP/1.1 %d %s\r\n", r.StatusCode, r.StatusText)
	if _, err := io.WriteString(w, line); err != nil {
		return err
	}

	// ヘッダ群
	for key, value := range r.Headers {
		header := fmt.Sprintf("%s: %s\r\n", key, value)
		if _, err := io.WriteString(w, header); err != nil {
			return err
		}
	}

	// 空行（ヘッダ終了の合図）
	if _, err := io.WriteString(w, "\r\n"); err != nil {
		return err
	}

	// ボディ
	if len(r.Body) > 0 {
		if _, err := w.Write(r.Body); err != nil {
			return err
		}
	}

	return nil
}

// --- レスポンス生成のヘルパー ---

// ResponseOK は200 OKレスポンスを生成する。
func ResponseOK(contentType string, body []byte) *Response {
	resp := NewResponse(200, "OK")
	resp.SetBody(contentType, body)
	return resp
}

// ResponseJSON は200 OKのJSONレスポンスを生成する。
func ResponseJSON(body []byte) *Response {
	return ResponseOK("application/json", body)
}

// ResponseHTML は200 OKのHTMLレスポンスを生成する。
func ResponseHTML(body []byte) *Response {
	return ResponseOK("text/html; charset=utf-8", body)
}

// ResponseNotFound は404 Not Foundレスポンスを生成する。
func ResponseNotFound() *Response {
	resp := NewResponse(404, "Not Found")
	resp.SetBody("text/plain; charset=utf-8", []byte("404 Not Found\n"))
	return resp
}

// ResponseMethodNotAllowed は405 Method Not Allowedレスポンスを生成する。
func ResponseMethodNotAllowed() *Response {
	resp := NewResponse(405, "Method Not Allowed")
	resp.SetBody("text/plain; charset=utf-8", []byte("405 Method Not Allowed\n"))
	return resp
}

// ResponseBadRequest は400 Bad Requestレスポンスを生成する。
func ResponseBadRequest(msg string) *Response {
	resp := NewResponse(400, "Bad Request")
	resp.SetBody("text/plain; charset=utf-8", []byte(msg+"\n"))
	return resp
}

// ResponseInternalError は500 Internal Server Errorレスポンスを生成する。
func ResponseInternalError(msg string) *Response {
	resp := NewResponse(500, "Internal Server Error")
	resp.SetBody("text/plain; charset=utf-8", []byte(msg+"\n"))
	return resp
}
