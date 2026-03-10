#ifndef WEBRTC_H
#define WEBRTC_H

#include <string>
#include <random>
#include <sstream>
#include <chrono>
#include <atomic>
#include <unordered_map>
#include <mutex>
#include <memory>
#include "../core.h"

// 使用 libdatachannel 命名空间
using namespace rtc;
using namespace std::chrono_literals;
using json = nlohmann::json;

/**
 * @brief WebRTC 客户端会话结构体
 * 用于维护每一个 WebRTC 连接的状态和媒体轨道信息
 */
struct RtcClientSession {
    std::shared_ptr<rtc::Track> videoTrack; // 视频轨道对象，用于向客户端推送数据
    int payloadType = -1;                   // RTP 负载类型 (协商结果，如 96/102 等)
    rtc::SSRC ssrc;                         // 同步源标识符 (SSRC)，RTP 流的唯一标识
    std::atomic<bool> isRunning{true};      // 会话运行状态标志
};

/**
 * @brief WebRtcServer 类
 * 核心功能：
 * 1. 建立信令通道 (WebSocket)
 * 2. 协商 WebRTC 连接 (SDP/ICE)
 * 3. 桥接本地 UDP 视频流到 WebRTC 轨道 (UDP 6000 -> WebRTC Track)
 */
class WebRtcServer {
public:
    using Configuration = WebSocketServer::Configuration;

    /**
     * @brief 构造函数：初始化并启动 UDP 视频流接收线程
     * @param serverConfig WebSocket 服务器配置 (端口等)
     */
    WebRtcServer(WebSocketServer::Configuration serverConfig);
    
    /**
     * @brief 析构函数：清理资源并停止接收线程
     */
    ~WebRtcServer();
    
    /**
     * @brief 启动信令处理流程
     * 监听 WebSocket 连接并处理 SDP 交换
     */
    void handleClientConnection();
    
    /**
     * @brief 获取指定客户端的会话状态
     * @param id 客户端 UUID
     */
    std::shared_ptr<RtcClientSession> getSession(const std::string& id);
    
    /**
     * @brief 通过 DataChannel 向所有客户端广播消息 (如 AI 检测结果)
     * @param message 消息字符串
     */
    static void broadcastDataMessage(std::string message);

private:
    WebSocketServer::Configuration config_;   
    WebSocketServer wsServer_;

    // 存储所有活跃的 PeerConnection (ID -> PC)
    std::unordered_map<std::string, std::shared_ptr<rtc::PeerConnection>> peerConnections_;
    
    // 映射 WebSocket 原始指针到客户端 ID (用于清理)
    std::unordered_map<WebSocket*, std::string> webSocketToIdMap_; 
    
    // 存储所有客户端的媒体会话状态 (ID -> Session)
    std::unordered_map<std::string, std::shared_ptr<RtcClientSession>> clientSessions_; 

    // 存储所有活跃的 DataChannel (ID -> DC)
    static std::unordered_map<std::string, std::shared_ptr<rtc::DataChannel>> activeDataChannels_;

    mutable std::mutex mapMutex_;     // 保护连接信息的互斥锁
    mutable std::mutex sessionMutex_; // 保护会话状态的互斥锁

    /**
     * @brief 创建一个新的 WebRTC 连接 (核心工厂方法)
     */
    std::shared_ptr<PeerConnection> createPeerConnection(
        const rtc::Configuration& rtcConfig,
        std::weak_ptr<WebSocket> wsWeak,
        const std::string& clientId
    );

    /**
     * @brief 清理并移除断开的连接
     */
    void removeClient(const std::string& clientId);

    // --- UDP 桥接相关 ---
    int udpSocket_ = -1;                      // 本地数据接收 Socket
    std::thread udpRecvThread_;                // 数据转发工作线程
    std::atomic<bool> isServerRunning_{false}; // 全局运行标志
};

#endif // WEBRTC_H