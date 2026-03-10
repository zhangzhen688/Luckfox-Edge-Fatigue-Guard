#ifndef OLLAMA_CLIENT_H
#define OLLAMA_CLIENT_H

#include <string>
#include <iostream>
#include <vector>

/**
 * @brief Ollama 客户端类
 * 用于和 Ollama 服务器直接进行 HTTP 通信
 */
class OllamaClient {
public:
    /**
     * @brief 构造函数
     * @param host Ollama 服务器 IP 地址 (例如 "172.32.0.100")
     * @param port Ollama 服务器端口 (通常是 11434)
     */
    OllamaClient(const std::string& host, int port);
    
    /**
     * @brief 发送 prompt 给 Ollama 并获取回复
     * 
     * @param prompt 用户问题或系统检测到的状态描述
     * @param system_context 系统角色的设定 (System Prompt)，例如 "你是一个车载助手..."
     * @return std::string AI 返回的文本内容
     */
    std::string Ask(const std::string& prompt, const std::string& system_context = "");

public:
    /**
     * @brief 静态辅助函数：异步触发 Ollama 决策
     * 内部实现了线程分离和冷却机制，避免阻塞主线程
     * @param state_desc 驾驶员状态描述
     */
    static void TriggerAsync(const std::string& state_desc);

private:
    std::string host_;
    int port_;

    /**
     * @brief 简单的 HTTP POST 实现
     * 使用原始 Socket 发送请求，避免引入 curl 等外部依赖
     */
    std::string SendPostRequest(const std::string& json_body);
};

#endif // OLLAMA_CLIENT_H
