#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <cstring>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <nlohmann/json.hpp>

// 使用 nlohmann/json 解析
using json = nlohmann::json;

#define PORT 8899
#define MAX_SIZE 4096

int main() {
    int sockfd;
    char buffer[MAX_SIZE];
    struct sockaddr_in servaddr, cliaddr;

    // 创建 UDP Socket
    if ((sockfd = socket(AF_INET, SOCK_DGRAM, 0)) < 0) {
        perror("socket creation failed");
        return 1;
    }

    memset(&servaddr, 0, sizeof(servaddr));
    memset(&cliaddr, 0, sizeof(cliaddr));

    // 绑定地址信息
    servaddr.sin_family = AF_INET; // IPv4
    servaddr.sin_addr.s_addr = inet_addr("127.0.0.1"); // Localhost
    servaddr.sin_port = htons(PORT);

    // Bind
    if (bind(sockfd, (const struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) {
        perror("bind failed");
        close(sockfd);
        return 1;
    }

    std::cout << "[Hardware] Hardware Executor Started. Listening on UDP 127.0.0.1:" << PORT << "..." << std::endl;

    while (true) {
        socklen_t len = sizeof(cliaddr);
        // 接收消息 (阻塞)
        int n = recvfrom(sockfd, (char *)buffer, MAX_SIZE, 
                    MSG_WAITALL, (struct sockaddr *) &cliaddr, &len);
        
        if (n > 0) {
            buffer[n] = '\0';
            std::string msg(buffer);

            // 如果收到退出指令 (可选)
            if (msg == "exit") {
                break;
            }

            std::cout << "[Hardware] Received Raw Message: " << msg << std::endl;

            try {
                // 解析 JSON
                auto j = json::parse(msg);
                std::string action = j.value("action", "Unknown");
                std::string reason = j.value("reason", "No reason provided");

                // 执行逻辑 (此处仅打印)
                // 在这里添加你的硬件控制代码，例如调用 system() 或 GPIO 操作
                std::cout << "========================================" << std::endl;
                std::cout << "[Hardware] Execute Action: " << action << std::endl;
                std::cout << "[Hardware] Reason:         " << reason << std::endl;
                std::cout << "========================================" << std::endl;

            } catch (json::parse_error& e) {
                std::cerr << "[Hardware] JSON Parse Error: " << e.what() << std::endl;
            } catch (std::exception& e) {
                std::cerr << "[Hardware] Error: " << e.what() << std::endl;
            }
        }
    }

    close(sockfd);
    std::cout << "[Hardware] Program Exited." << std::endl;
    return 0;
}
