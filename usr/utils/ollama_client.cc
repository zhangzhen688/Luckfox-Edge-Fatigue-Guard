#include "ollama_client.h"
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <sstream>
#include <thread>
#include <fcntl.h> 
#include <sys/stat.h>

// 使用 nlohmann/json 库进行 JSON 解析
// 注意：确保项目中已包含 json.hpp
#include <nlohmann/json.hpp> 

using json = nlohmann::json;

OllamaClient::OllamaClient(const std::string& host, int port) 
    : host_(host), port_(port) {}

void OllamaClient::TriggerAsync(const std::string& state_desc) {
    static bool is_processing_ai = false;
    
    if (is_processing_ai) return;
    is_processing_ai = true;

    std::thread([state_desc]() {
        OllamaClient ollama("172.32.0.100", 11434);
        
        std::string prompt = "驾驶员状态异常：" + state_desc + "。\n"
                                "可操作项：[播放音乐, 打开车窗, 开启风扇, 语音提醒]。\n"
                                "请选择一项操作。只返回 JSON 格式：{\"action\": \"...\", \"reason\": \"...\"}";
        std::string system_ctx = "你是一个车载驾驶安全助手。只输出 JSON。";

        std::cout << "[System] 触发 AI 决策: " << state_desc << std::endl;
        std::string response = ollama.Ask(prompt, system_ctx);
        std::cout << "[Ollama] 决策结果: " << response << std::endl;
        
        // --- IPC 通信部分 ---
        // 使用 UDP Localhost Socket 通知执行程序
        // 目标: 127.0.0.1:8899
        int sockfd;
        struct sockaddr_in servaddr;

        if ((sockfd = socket(AF_INET, SOCK_DGRAM, 0)) >= 0) {
            memset(&servaddr, 0, sizeof(servaddr));
            servaddr.sin_family = AF_INET;
            servaddr.sin_port = htons(8899);
            servaddr.sin_addr.s_addr = inet_addr("127.0.0.1");

            // 发送数据
            sendto(sockfd, response.c_str(), response.length(), 
                0, (const struct sockaddr *) &servaddr, sizeof(servaddr));
            
            close(sockfd);
            std::cout << "[System] 已通过 UDP 发送至执行程序" << std::endl;
        } else {
             perror("[System] 无法创建 UDP Socket");
        }
        // -------------------

        sleep(5);
        is_processing_ai = false;
    }).detach();
}

std::string OllamaClient::Ask(const std::string& prompt, const std::string& system_context) {
    try {
        json payload;
        // 指定模型名称，建议使用 qwen3:1.7b 这样的小模型以保证速度
        payload["model"] = "qwen3:1.7b"; 
        payload["stream"] = false; // 关闭流式输出，一次性获取完整回复
        
        json messages = json::array();
        
        // 如果有系统上下文，先添加系统提示词
        if (!system_context.empty()) {
            messages.push_back({
                {"role", "system"},
                {"content", system_context}
            });
        }
        
        // 添加用户的 Prompt
        messages.push_back({
            {"role", "user"},
            {"content", prompt}
        });
        
        payload["messages"] = messages;

        // 发送 HTTP 请求
        std::string reply_json = SendPostRequest(payload.dump());
        
        if (reply_json.empty()) return "Error: No response";

        // 解析 HTTP 响应
        // HTTP 头部和正文通过 "\r\n\r\n" 分隔
        size_t body_pos = reply_json.find("\r\n\r\n");
        if (body_pos != std::string::npos) {
            std::string body = reply_json.substr(body_pos + 4);
            auto j = json::parse(body);
            
            // 提取回复内容
            if (j.contains("message") && j["message"].contains("content")) {
                std::string content = j["message"]["content"];
                // 注意：如果模型输出包含 <think> 标签，可以在此处过滤
                std::string start_tag = "<think>";
                std::string end_tag = "</think>";
                size_t start_pos = content.find(start_tag);
                size_t end_pos = content.find(end_tag);

                if (start_pos != std::string::npos && end_pos != std::string::npos && end_pos > start_pos) {
                    content.erase(start_pos, end_pos - start_pos + end_tag.length());
                }
                
                // 去除可能残留的首尾空格
                const char* ws = " \t\n\r\f\v";
                content.erase(0, content.find_first_not_of(ws));
                content.erase(content.find_last_not_of(ws) + 1);

                return content;
            }
        }
        
        return "Error: Invalid format";

    } catch (const std::exception& e) {
        std::cerr << "[OllamaClient] 异常: " << e.what() << std::endl;
        return "";
    }
}

std::string OllamaClient::SendPostRequest(const std::string& json_body) {
    // 1. 创建 Socket
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == -1) {
        perror("Socket creation failed");
        return "";
    }

    // 2. 设置服务器地址结构体
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port_);
    
    // 将 IP 字符串转换为二进制格式
    if (inet_pton(AF_INET, host_.c_str(), &server_addr.sin_addr) <= 0) {
        perror("Invalid address/ Address not supported");
        close(sock);
        return "";
    }

    // 3. 设置超时时间 (5秒)
    // 防止网络不通时程序卡死
    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);

    // 4. 连接服务器
    if (connect(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection Failed");
        close(sock);
        return "";
    }

    // 5. 构造 HTTP POST 请求报文
    std::stringstream request;
    request << "POST /api/chat HTTP/1.1\r\n";
    request << "Host: " << host_ << "\r\n";
    request << "Content-Type: application/json\r\n";
    request << "Content-Length: " << json_body.length() << "\r\n";
    request << "Connection: close\r\n";
    request << "\r\n";
    request << json_body;

    // 6. 发送数据
    std::string req_str = request.str();
    if (send(sock, req_str.c_str(), req_str.length(), 0) < 0) {
        perror("Send failed");
        close(sock);
        return "";
    }

    // 7. 接收响应
    std::string response;
    char buffer[4096];
    while (true) {
        int bytes = recv(sock, buffer, sizeof(buffer) - 1, 0);
        if (bytes <= 0) break; // 读取完毕或连接关闭
        buffer[bytes] = '\0';
        response += buffer;
    }

    close(sock);
    return response;
}
