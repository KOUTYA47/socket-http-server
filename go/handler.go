package main

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"sync"
)

// --- Welcome ハンドラ ---

// HandleWelcome は GET / に対するウェルカムページを返す。
func HandleWelcome(req *Request) *Response {
	html := `<!DOCTYPE html>
<html>
<head><title>HTTP/1.1 Server from Scratch</title></head>
<body>
  <h1>Welcome to the HTTP/1.1 Server</h1>
  <p>This server is built from raw TCP sockets in Go.</p>
  <ul>
    <li><a href="/health">Health Check</a></li>
    <li><a href="/static/index.html">Static File</a></li>
  </ul>
</body>
</html>`
	return ResponseHTML([]byte(html))
}

// --- Health Check ハンドラ ---

// HandleHealth は GET /health に対するJSON応答を返す。
func HandleHealth(req *Request) *Response {
	data := map[string]string{"status": "ok"}
	body, _ := json.Marshal(data)
	return ResponseJSON(body)
}

// --- Users ハンドラ（インメモリCRUD） ---

// User はユーザデータを表す構造体。
type User struct {
	ID   int    `json:"id"`
	Name string `json:"name"`
}

// userStore はインメモリのユーザストア。並行アクセスをmutexで保護する。
var userStore = struct {
	mu    sync.Mutex
	users []User
	nextID int
}{nextID: 1}

// HandleGetUsers は GET /users でユーザ一覧をJSON返却する。
func HandleGetUsers(req *Request) *Response {
	userStore.mu.Lock()
	defer userStore.mu.Unlock()

	body, _ := json.Marshal(userStore.users)
	return ResponseJSON(body)
}

// HandleCreateUser は POST /users でユーザを作成する。
// リクエストボディからJSON（{"name":"..."}）を読み取る。
func HandleCreateUser(req *Request) *Response {
	var input struct {
		Name string `json:"name"`
	}
	if err := req.JSONBody(&input); err != nil {
		return ResponseBadRequest("invalid JSON: " + err.Error())
	}
	if input.Name == "" {
		return ResponseBadRequest("name is required")
	}

	userStore.mu.Lock()
	user := User{ID: userStore.nextID, Name: input.Name}
	userStore.nextID++
	userStore.users = append(userStore.users, user)
	userStore.mu.Unlock()

	body, _ := json.Marshal(user)
	resp := NewResponse(201, "Created")
	resp.SetBody("application/json", body)
	return resp
}

// HandleUpdateUser は PUT /users でユーザ情報を更新する。
// リクエストボディに {"id":1, "name":"new name"} を期待する。
func HandleUpdateUser(req *Request) *Response {
	var input struct {
		ID   int    `json:"id"`
		Name string `json:"name"`
	}
	if err := req.JSONBody(&input); err != nil {
		return ResponseBadRequest("invalid JSON: " + err.Error())
	}

	userStore.mu.Lock()
	defer userStore.mu.Unlock()

	for i, u := range userStore.users {
		if u.ID == input.ID {
			userStore.users[i].Name = input.Name
			body, _ := json.Marshal(userStore.users[i])
			return ResponseJSON(body)
		}
	}

	return ResponseNotFound()
}

// HandleDeleteUser は DELETE /users でユーザを削除する。
// リクエストボディに {"id":1} を期待する。
func HandleDeleteUser(req *Request) *Response {
	var input struct {
		ID int `json:"id"`
	}
	if err := req.JSONBody(&input); err != nil {
		return ResponseBadRequest("invalid JSON: " + err.Error())
	}

	userStore.mu.Lock()
	defer userStore.mu.Unlock()

	for i, u := range userStore.users {
		if u.ID == input.ID {
			userStore.users = append(userStore.users[:i], userStore.users[i+1:]...)
			data := map[string]string{"status": "deleted"}
			body, _ := json.Marshal(data)
			return ResponseJSON(body)
		}
	}

	return ResponseNotFound()
}

// --- 静的ファイル配信ハンドラ ---

// StaticHandler は静的ファイル配信用のハンドラを生成する。
// baseDir はファイルを配信するディレクトリのルートパス。
// prefix はURLパスのプレフィックス（例: "/static/"）。
//
// セキュリティ:
//   - パストラバーサル攻撃（"../../../etc/passwd" 等）を防止するため、
//     filepath.Cleanで正規化した後、baseDirの外に出ていないか検証する。
func StaticHandler(baseDir, prefix string) HandlerFunc {
	absBase, err := filepath.Abs(baseDir)
	if err != nil {
		panic(fmt.Sprintf("invalid static base dir: %s", baseDir))
	}

	return func(req *Request) *Response {
		// URLパスからプレフィックスを除去してファイルパスを得る
		relPath := strings.TrimPrefix(req.Path, prefix)
		if relPath == "" {
			relPath = "index.html"
		}

		// パストラバーサル防止: ".." を含むパスを拒否
		if strings.Contains(relPath, "..") {
			return ResponseBadRequest("invalid path")
		}

		// ファイルパスを組み立て、baseDirの外に出ていないか二重チェック
		fullPath := filepath.Join(absBase, relPath)
		absPath, err := filepath.Abs(fullPath)
		if err != nil || !strings.HasPrefix(absPath, absBase) {
			return ResponseBadRequest("invalid path")
		}

		// ファイル読み込み
		data, err := os.ReadFile(absPath)
		if err != nil {
			if os.IsNotExist(err) {
				return ResponseNotFound()
			}
			return ResponseInternalError("failed to read file")
		}

		// 拡張子からContent-Typeを判定
		contentType := detectContentType(absPath)
		return ResponseOK(contentType, data)
	}
}

// detectContentType は拡張子に基づいてContent-Typeを返す。
// net/httpのDetectContentTypeは使わず、手動でマッピングする（学習目的）。
func detectContentType(path string) string {
	ext := strings.ToLower(filepath.Ext(path))
	types := map[string]string{
		".html": "text/html; charset=utf-8",
		".css":  "text/css; charset=utf-8",
		".js":   "application/javascript",
		".json": "application/json",
		".png":  "image/png",
		".jpg":  "image/jpeg",
		".jpeg": "image/jpeg",
		".gif":  "image/gif",
		".svg":  "image/svg+xml",
		".ico":  "image/x-icon",
		".txt":  "text/plain; charset=utf-8",
	}
	if ct, ok := types[ext]; ok {
		return ct
	}
	return "application/octet-stream"
}
