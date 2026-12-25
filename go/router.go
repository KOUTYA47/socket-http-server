package main

import "strings"

// HandlerFunc はHTTPリクエストを受け取り、レスポンスを返す関数型。
// net/httpのHandlerFuncに相当するが、自作のRequest/Responseを使う。
type HandlerFunc func(req *Request) *Response

// routeKey はルーティングテーブルのキー。メソッドとパスの組み合わせ。
type routeKey struct {
	method string
	path   string
}

// Router はパス+メソッドからハンドラへのマッピングを管理する。
//
// ルーティングの仕組み:
//   - 完全一致のルートを登録（例: GET /health）
//   - プレフィックスマッチのルートも登録可能（例: GET /static/ 以下すべて）
//   - メソッドが一致しない場合は 405 Method Not Allowed
//   - パスが一致しない場合は 404 Not Found
type Router struct {
	routes  map[routeKey]HandlerFunc // 完全一致ルート
	prefixes []prefixRoute           // プレフィックスマッチルート
}

// prefixRoute はプレフィックスマッチ用のルート定義。
type prefixRoute struct {
	method  string
	prefix  string
	handler HandlerFunc
}

// NewRouter は空のルーターを生成する。
func NewRouter() *Router {
	return &Router{
		routes: make(map[routeKey]HandlerFunc),
	}
}

// Handle は指定メソッド+パスの完全一致ルートを登録する。
func (rt *Router) Handle(method, path string, handler HandlerFunc) {
	rt.routes[routeKey{method: method, path: path}] = handler
}

// HandlePrefix は指定プレフィックスに一致するすべてのパスを処理するルートを登録する。
// 例: HandlePrefix("GET", "/static/", staticHandler) で /static/ 以下すべてに対応。
func (rt *Router) HandlePrefix(method, prefix string, handler HandlerFunc) {
	rt.prefixes = append(rt.prefixes, prefixRoute{
		method:  method,
		prefix:  prefix,
		handler: handler,
	})
}

// GET は GET メソッドのルートを登録するショートカット。
func (rt *Router) GET(path string, handler HandlerFunc) {
	rt.Handle("GET", path, handler)
}

// POST は POST メソッドのルートを登録するショートカット。
func (rt *Router) POST(path string, handler HandlerFunc) {
	rt.Handle("POST", path, handler)
}

// PUT は PUT メソッドのルートを登録するショートカット。
func (rt *Router) PUT(path string, handler HandlerFunc) {
	rt.Handle("PUT", path, handler)
}

// DELETE は DELETE メソッドのルートを登録するショートカット。
func (rt *Router) DELETE(path string, handler HandlerFunc) {
	rt.Handle("DELETE", path, handler)
}

// Dispatch はリクエストに対応するハンドラを検索して実行する。
//
// 探索順序:
//  1. 完全一致ルートを検索
//  2. プレフィックスマッチルートを検索
//  3. パスは一致するがメソッドが違う → 405 Method Not Allowed
//  4. いずれにも一致しない → 404 Not Found
func (rt *Router) Dispatch(req *Request) *Response {
	// 1. 完全一致
	key := routeKey{method: req.Method, path: req.Path}
	if handler, ok := rt.routes[key]; ok {
		return handler(req)
	}

	// 2. プレフィックスマッチ
	for _, pr := range rt.prefixes {
		if pr.method == req.Method && strings.HasPrefix(req.Path, pr.prefix) {
			return pr.handler(req)
		}
	}

	// 3. メソッド違いチェック（パスは一致するがメソッドが異なるケース）
	if rt.pathExists(req.Path) {
		return ResponseMethodNotAllowed()
	}

	// 4. 該当なし
	return ResponseNotFound()
}

// pathExists は指定パスに対していずれかのメソッドでルートが存在するか確認する。
func (rt *Router) pathExists(path string) bool {
	for key := range rt.routes {
		if key.path == path {
			return true
		}
	}
	for _, pr := range rt.prefixes {
		if strings.HasPrefix(path, pr.prefix) {
			return true
		}
	}
	return false
}
