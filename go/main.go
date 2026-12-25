package main

import (
	"log"
	"os"
	"path/filepath"
)

func main() {
	// 静的ファイルのベースディレクトリを実行ファイルの場所から解決する
	execDir, err := os.Getwd()
	if err != nil {
		log.Fatal(err)
	}
	staticDir := filepath.Join(execDir, "static")

	// ルーター設定
	router := NewRouter()

	// Step 5: ルーティング
	router.GET("/", HandleWelcome)
	router.GET("/health", HandleHealth)

	// Step 7: 複数HTTPメソッド対応
	router.GET("/users", HandleGetUsers)
	router.POST("/users", HandleCreateUser)
	router.PUT("/users", HandleUpdateUser)
	router.DELETE("/users", HandleDeleteUser)

	// Step 6: 静的ファイル配信
	router.HandlePrefix("GET", "/static/", StaticHandler(staticDir, "/static/"))

	// サーバ起動（引数でポートを指定できる）
	addr := ":8080"
	if len(os.Args) > 1 {
		addr = ":" + os.Args[1]
	}
	server := &Server{
		Addr:   addr,
		Router: router,
	}

	log.Printf("Starting HTTP/1.1 server on http://localhost%s", server.Addr)
	log.Fatal(server.ListenAndServe())
}
