#ifndef SIMPLE_HTTP_SERVER_H
#define SIMPLE_HTTP_SERVER_H

#include <string>

// 简单的单线程 HTTP 服务器，基于 epoll 实现
class HttpServer {
public:
    HttpServer();
    ~HttpServer();

    // 初始化服务器，绑定端口
    bool Start(int port);
    
    // 停止服务器
    void Stop();

    // 轮询事件 (非阻塞)，在主循环中调用
    // timeout_ms: 等待超时时间
    void Poll(int timeout_ms);

private:
    int server_fd_; // 监听 Socket
    int epoll_fd_;  // epoll 实例句柄
    
    // 处理新客户端连接
    void HandleNewConnection();
    
    // 处理客户端请求 (读取 -> 响应 -> 关闭)
    void HandleClientRequest(int client_fd);
    
    // 读取静态文件内容
    char* ReadFileContent(const char* filepath, long* out_size);
};

#endif // SIMPLE_HTTP_SERVER_H