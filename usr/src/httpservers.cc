#include "httpservers.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <cerrno>
#include <csignal>

// 常量定义
static const int kMaxEvents = 10;
static const int kBufferSize = 4096;
static const char* kStaticFilePath = "/rv1.0/assets/client.html";

HttpServer::HttpServer() : server_fd_(-1), epoll_fd_(-1) {}

HttpServer::~HttpServer() {
    Stop();
}

bool HttpServer::Start(int port) {
    if (server_fd_ != -1) return true; // 已经启动

    // 防止 write 到关闭的 socket 导致进程退出
    signal(SIGPIPE, SIG_IGN);

    // 1. 创建 Socket
    server_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd_ == -1) {
        perror("HttpServer: socket creation failed");
        return false;
    }

    // 2. 设置端口复用 (SO_REUSEADDR)
    int opt = 1;
    if (setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        perror("HttpServer: setsockopt failed");
        Stop();
        return false;
    }

    // 3. 设置非阻塞模式
    int flags = fcntl(server_fd_, F_GETFL, 0);
    fcntl(server_fd_, F_SETFL, flags | O_NONBLOCK);

    // 4. 绑定 IP 和 端口
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY; // 0.0.0.0
    address.sin_port = htons(port);
    if (bind(server_fd_, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("HttpServer: bind failed");
        Stop();
        return false;
    }

    // 5. 开始监听 (注意：listen 是非阻塞的，它只是把 Socket 标记为"被动监听"状态)
    // 第二个参数 5 并不是"打开5个门"，而是"门口的等待区座位数" (Backlog)。
    // 意思是一瞬间如果有 100 个人同时挤进来，操作系统会帮我们先暂存 5 个排队的。
    // 第 6 个人就会收到"连接被拒绝"或者超时。
    // 只要我们的程序(accept)处理得够快，这个排队区通常不需要太大。
    if (listen(server_fd_, 5) < 0) {
        perror("HttpServer: listen failed");
        Stop();
        return false;
    }

    // 6. 创建 epoll 实例
    epoll_fd_ = epoll_create1(0);
    if (epoll_fd_ == -1) {
        perror("HttpServer: epoll_create1 failed");
        Stop();
        return false;
    }

    // 7. 将 server socket 添加到 epoll 监控，关注可读事件
    struct epoll_event ev;
    ev.events = EPOLLIN; 
    ev.data.fd = server_fd_;
    if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, server_fd_, &ev) == -1) {
        perror("HttpServer: epoll_ctl add server failed");
        Stop();
        return false;
    }

    printf("HttpServer started on port %d\n", port);
    return true;
}

void HttpServer::Stop() {
    if (server_fd_ != -1) {
        close(server_fd_);
        server_fd_ = -1;
    }
    if (epoll_fd_ != -1) {
        close(epoll_fd_);
        epoll_fd_ = -1;
    }
}

// 辅助函数：设置 Socket 为非阻塞
static int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

void HttpServer::Poll(int timeout_ms) {
    if (epoll_fd_ == -1) return;

    // [Step 1] 安保人员查岗
    struct epoll_event events[kMaxEvents];
    int nfds = epoll_wait(epoll_fd_, events, kMaxEvents, timeout_ms);

    if (nfds == -1) {
        // perror("epoll_wait"); 
        return;
    }

    // [Step 2] 逐一处理事件
    for (int n = 0; n < nfds; ++n) {
        int fd = events[n].data.fd;
        
        if (fd == server_fd_) {
            // [A] 有新客人敲门 -> Accept
            HandleNewConnection();
        } else {
            // [B] 屋里的客人说话了 -> Read & Write
            if (events[n].events & EPOLLIN) {
                HandleClientRequest(fd);
            }
        }
    }
}

void HttpServer::HandleNewConnection() {
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    
    // [Step 3] 开门迎客
    int client_fd = accept(server_fd_, (struct sockaddr *)&client_addr, &client_len);
    if (client_fd == -1) return;

    printf("New connection from %s:%d\n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

    // 关键修正：将 client_fd 设为非阻塞，并加入 epoll 监控
    // 这样 read 就不会卡死主线程了
    set_nonblocking(client_fd);
    
    struct epoll_event ev;
    ev.events = EPOLLIN | EPOLLET; // 边缘触发模式 (Edge Triggered)
    ev.data.fd = client_fd;
    
    if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, client_fd, &ev) == -1) {
        perror("epoll_ctl: add client");
        close(client_fd);
    }
}

void HttpServer::HandleClientRequest(int client_fd) {
    char buffer[kBufferSize] = {0};
    
    // [Step 5] 尝试读取
    // 因为设置了非阻塞，如果没有数据这里会立刻返回 -1 (EAGAIN)，不会卡死
    ssize_t len = read(client_fd, buffer, kBufferSize - 1);
    
    if (len > 0) {
        printf("Read %zd bytes from client\n", len);
        // 读取成功，发送网页
        long file_size = 0;
        char* file_content = ReadFileContent(kStaticFilePath, &file_size);
        
        if (file_content) {
            char header[512];
            snprintf(header, sizeof(header), 
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=UTF-8\r\n"
                "Content-Length: %ld\r\n"
                "Connection: close\r\n"
                "\r\n", file_size);
            
            // 注意：write 也可能会阻塞，但对于小文件通常没问题
            // 严谨的做法是也监听 EPOLLOUT，但这里为了简单直接发
            // 1. 发送 Header (带循环重试)
            size_t header_len = strlen(header);
            size_t header_sent = 0;
            int h_retry = 0;
            while(header_sent < header_len && h_retry < 100) {
                ssize_t ret = write(client_fd, header + header_sent, header_len - header_sent);
                if (ret > 0) {
                    header_sent += ret;
                    h_retry = 0;
                } else if (ret == -1) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        usleep(1000); // 1ms
                        h_retry++;
                        continue;
                    }
                    break;
                }
            }

            // 2. 发送 Body (关键修复：循环发送大文件，处理非阻塞截断)
            size_t total_sent = 0;
            int retry_count = 0;
            // 限制最大重试时间防止死循环 (比如 2秒)
            while (total_sent < file_size && retry_count < 2000) { 
                ssize_t sent = write(client_fd, file_content + total_sent, file_size - total_sent);
                if (sent > 0) {
                    total_sent += sent;
                    retry_count = 0; // 有进度就重置计数
                } else if (sent == -1) {
                     if (errno == EAGAIN || errno == EWOULDBLOCK) {
                         usleep(1000); // 缓冲区满，等1ms
                         retry_count++;
                         continue;
                     }
                     perror("write body failed");
                     break; 
                }
            }
            free(file_content);
        } else {
            const char* not_found = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
            write(client_fd, not_found, strlen(not_found));
        }
        
        // 发送完毕，短连接直接关闭
        // 关闭 socket 会自动从 epoll 中移除
        close(client_fd);
        
    } else if (len == 0) {
        // 客户端主动断开
        close(client_fd);
    } else {
        // len < 0 (出错)
        // 如果是 EAGAIN 说明数据还没到，暂时不关，等下次 epoll 通知
        // 但如果是其他错误，就关闭
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            close(client_fd);
        }
    }
}

char* HttpServer::ReadFileContent(const char* filepath, long* out_size) {
    FILE* f = fopen(filepath, "rb");
    if (!f) return NULL;
    
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    char* content = (char*)malloc(size + 1);
    if (content) {
        if (fread(content, 1, size, f) != (size_t)size) {
            // 如果读取失败
            free(content);
            content = NULL;
        } else {
            content[size] = '\0';
        }
    }
    fclose(f);
    if (out_size) *out_size = content ? size : 0;
    return content;
}
