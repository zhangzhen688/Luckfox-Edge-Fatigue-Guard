#include "webrtc.h"
#include <iostream>
#include <arpa/inet.h>
#include <unistd.h>

// 静态成员变量初始化
std::unordered_map<std::string, std::shared_ptr<rtc::DataChannel>> WebRtcServer::activeDataChannels_;

/**
 * @brief 生成唯一标识符 (UUID)
 * 用于区分不同的 WebRTC 客户端
 */
static std::string generateUUID() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(0, 15);
    static std::uniform_int_distribution<> dis2(8, 11);

    std::stringstream ss;
    ss << std::hex;
    for (int i = 0; i < 8; i++) ss << dis(gen);
    ss << "-";
    for (int i = 0; i < 4; i++) ss << dis(gen);
    ss << "-4";
    for (int i = 0; i < 3; i++) ss << dis(gen);
    ss << "-";
    ss << dis2(gen);
    for (int i = 0; i < 3; i++) ss << dis(gen);
    ss << "-";
    for (int i = 0; i < 12; i++) ss << dis(gen);
    return ss.str();
}

template <class T> std::weak_ptr<T> make_weak_ptr(std::shared_ptr<T> ptr) { return ptr; }

/**
 * ============================================================================
 * [阶段 1] 初始化核心流程
 * ============================================================================
 * 1. 启动本地 UDP 监听 (Port 6000)
 * 2. 启动转发线程：将收到的 RTP 包转发到所有 WebRTC 客户端
 */
WebRtcServer::WebRtcServer(WebSocketServer::Configuration serverConfig)
    : config_(serverConfig), wsServer_(serverConfig) {
    
    // 1.1 创建本地 UDP Socket，接收来自 VENC 编码器的原始 RTP 数据流
    udpSocket_ = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    addr.sin_port = htons(6000);

    if (bind(udpSocket_, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) < 0) {
        throw std::runtime_error("Failed to bind UDP socket on 127.0.0.1:6000");
    }

    // 1.2 设置 Socket 接收缓冲区，减少高码率下的丢包
    int rcvBufSize = 1024 * 1024;
    setsockopt(udpSocket_, SOL_SOCKET, SO_RCVBUF, &rcvBufSize, sizeof(rcvBufSize));

    // 1.3 启动数据分发线程 (UDP 桥接线程)
    isServerRunning_ = true;
    udpRecvThread_ = std::thread([this] {
        const int BUFFER_SIZE = 2048;
        char buffer[BUFFER_SIZE];
        
        while (isServerRunning_) {
            int len = recv(udpSocket_, buffer, BUFFER_SIZE, 0);
            if (len <= 0) continue;

            auto* rtpHeader = reinterpret_cast<rtc::RtpHeader*>(buffer);

            // 遍历所有在线客户端，进行数据推送
            std::lock_guard<std::mutex> lock(sessionMutex_);
            for (auto& [clientId, session] : clientSessions_) {
                if (session->videoTrack && session->videoTrack->isOpen()) {
                    /**
                     * 关键技术点：动态 RTP 头修改
                     * webRTC 需要每个连接的 PayloadType 和 SSRC 与协商的一致。
                     * 我们从 6000 端口收到的可能是一个通用的 RTP，所以在这里动态修改头。
                     */
                    rtpHeader->setPayloadType(session->payloadType);
                    rtpHeader->setSsrc(session->ssrc);
                    
                    session->videoTrack->send(reinterpret_cast<const std::byte*>(buffer), len);
                }
            }
        }
    });
}

WebRtcServer::~WebRtcServer() {
    isServerRunning_ = false;
    if (udpRecvThread_.joinable()) {
        udpRecvThread_.join();
    }
    if (udpSocket_ >= 0) {
        close(udpSocket_);
    }
}

/**
 * ============================================================================
 * [阶段 2] 信令交换流程 (Signaling)
 * ============================================================================
 * 使用 WebSocket 作为信令载体，交换浏览器的 Offer 和服务端的 Answer
 */
void WebRtcServer::handleClientConnection() {
    wsServer_.onClient([this](std::shared_ptr<WebSocket> incoming) {
        auto clientWs = incoming;
        std::string clientId = "client_" + generateUUID();
        
        {
            std::lock_guard<std::mutex> lock(mapMutex_);
            webSocketToIdMap_[clientWs.get()] = clientId;
            std::cout << "[WebSocket] 新客户端连接，分配 ID: " << clientId << std::endl;
        }

        // 2.1 监听 WebSocket 关闭事件，执行清理
        clientWs->onClosed([this, clientWs]() {
            std::lock_guard<std::mutex> lock(mapMutex_);
            if (auto it = webSocketToIdMap_.find(clientWs.get()); it != webSocketToIdMap_.end()) {
                std::string id = it->second;
                removeClient(id);
                webSocketToIdMap_.erase(it);
            }
            std::cout << "[WebSocket] 客户端已断开" << std::endl;
        });

        // 2.2 核心信令处理函数
        clientWs->onMessage([this, wsWeak = make_weak_ptr(clientWs)](auto data) {
            if (!std::holds_alternative<std::string>(data)) return;
            
            try {
                json message = json::parse(std::get<std::string>(data));
                std::string clientId;
                {
                    std::lock_guard<std::mutex> lock(mapMutex_);
                    if (auto it = webSocketToIdMap_.find(wsWeak.lock().get()); it != webSocketToIdMap_.end()) {
                        clientId = it->second;
                    } else return;
                }

                std::string type = message["type"].get<std::string>();
                std::cout << "[Signaling] 收到消息类型: " << type << " 来自: " << clientId << std::endl;

                std::shared_ptr<rtc::PeerConnection> pc;
                if (auto jt = peerConnections_.find(clientId); jt != peerConnections_.end()) {
                    pc = jt->second;
                } else if (type == "offer") {
                    // 如果收到 Offer 且没有连接，则创建新连接
                    rtc::Configuration rtcConfig;
                    rtcConfig.forceMediaTransport = true; 
                    pc = createPeerConnection(rtcConfig, wsWeak, clientId);
                }

                if (!pc) return;

                // 处理 SDP (Offer/Answer)
                if (type == "offer" || type == "answer") {
                    std::string sdp = message["sdp"].get<std::string>();
                    pc->setRemoteDescription(rtc::Description(sdp, type));
                } 
                // 处理 ICE Candidate (网络物理地址交换)
                else if (type == "candidate") {
                    std::string candidate = message["candidate"].get<std::string>();
                    std::string mid = message["sdpMid"].get<std::string>();
                    pc->addRemoteCandidate(rtc::Candidate(candidate, mid));
                }
            } catch (const std::exception& e) {
                std::cerr << "[Signaling] 错误: " << e.what() << std::endl;
            }
        });
    });
}

/**
 * ============================================================================
 * [阶段 3] 创建 WebRTC 核心连接 (PeerConnection)
 * ============================================================================
 * 配置流媒体轨道 (Track) 和数据通道 (DataChannel)
 */
std::shared_ptr<PeerConnection> WebRtcServer::createPeerConnection(
    const rtc::Configuration& rtcConfig,
    std::weak_ptr<WebSocket> wsWeak,
    const std::string& clientId
) {
    auto pc = std::make_shared<PeerConnection>(rtcConfig);
    auto session = std::make_shared<RtcClientSession>();
    
    // 3.1 手动分配 SSRC，用于 RTP 流标识
    session->ssrc = 42; 

    // 3.2 定义视频轨道属性 (H.264 Only)
    // 强制使用 Payload Type 96 映射到 H.264 编码
    Description::Video videoMedia("video", Description::Direction::SendOnly);
    videoMedia.addH264Codec(96); 
    videoMedia.addSSRC(session->ssrc, "video-payload");
    
    // 3.3 将轨道添加到 WebRTC 连接中
    session->videoTrack = pc->addTrack(videoMedia);

    // 3.4 监听连接状态变化回调
    pc->onStateChange([](PeerConnection::State state) {
        std::cout << "[WebRTC] 连接状态变更为: " << state << std::endl;
    });

    // 3.5 轨道协商反馈 (当浏览器返回它的能力集时)
    pc->onTrack([session](std::shared_ptr<Track> remoteTrack) {
        auto desc = remoteTrack->description();
        
        // [User Legacy Logic] Check direction. Original code required SendOnly.
        if (desc.direction() != Description::Direction::SendOnly) return;

        // 寻找匹配的 H.264 负载类型
        for (int pt : desc.payloadTypes()) {
            auto rtpMap = desc.rtpMap(pt);
            if (rtpMap->format == "H264") {
                session->payloadType = pt;
                std::cout << "[WebRTC] 媒体协商成功，PayloadType: " << pt << std::endl;
                
                // [User Legacy Logic] 必须将 SSRC 注入到协商后的描述中，并更新会话的轨道指针
                // 这确保了后续发送的数据包能够被正确关联
                desc.addSSRC(session->ssrc, "video-send", "0");
                remoteTrack->setDescription(desc);
                session->videoTrack = remoteTrack;
                
                break;
            }
        }
    });

    // 3.6 初始化 DataChannel (用于发送检测文本消息)
    pc->onDataChannel([this, clientId](std::shared_ptr<rtc::DataChannel> dc) {
        std::cout << "[DataChannel] 已建立，客户端: " << clientId << std::endl;

        dc->onClosed([clientId]() { 
            activeDataChannels_.erase(clientId);
            std::cout << "[DataChannel] 已关闭，客户端: " << clientId << std::endl; 
        });

        activeDataChannels_[clientId] = dc;
    });

    /**
     * ============================================================================
     * [阶段 4] 本地信息反馈回调
     * ============================================================================
     * 当本地 PC 生成了 SDP 或 ICE 候选时，通过 WebSocket 发送给浏览器
     */
    pc->onLocalDescription([wsWeak, clientId](Description description) {
        json message = {
            {"id", clientId},
            {"type", description.typeString()},
            {"sdp", std::string(description)}
        };
        if (auto ws = wsWeak.lock()) ws->send(message.dump());
    });

    pc->onLocalCandidate([wsWeak, clientId](Candidate candidate) {
        json message = {
            {"id", clientId},
            {"type", "candidate"},
            {"candidate", std::string(candidate)},
            {"sdpMid", candidate.mid()}
        };
        if (auto ws = wsWeak.lock()) ws->send(message.dump());
    });

    // 保存连接和会话引用
    {
        std::lock_guard<std::mutex> lock(sessionMutex_);
        clientSessions_[clientId] = session;
    }
    peerConnections_[clientId] = pc;

    return pc;
}

/**
 * ============================================================================
 * [阶段 5] 资源清理与管理
 * ============================================================================
 */
void WebRtcServer::removeClient(const std::string& clientId) {
    if (auto it = peerConnections_.find(clientId); it != peerConnections_.end()) {
        it->second->close();
        peerConnections_.erase(it);
    }
    
    if (auto it = activeDataChannels_.find(clientId); it != activeDataChannels_.end()) {
        it->second->close();
        activeDataChannels_.erase(it);
    }

    {
        std::lock_guard<std::mutex> lock(sessionMutex_);
        if (auto it = clientSessions_.find(clientId); it != clientSessions_.end()) {
            it->second->isRunning.store(false);
            clientSessions_.erase(it);
        }
    }
    std::cout << "[Manager] 客户端资源已完全回收: " << clientId << std::endl;
}

std::shared_ptr<RtcClientSession> WebRtcServer::getSession(const std::string& id) {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    if (auto it = clientSessions_.find(id); it != clientSessions_.end()) {
        return it->second;
    }
    return nullptr;
}

void WebRtcServer::broadcastDataMessage(std::string message) {
    // 遍历所有数据通道发送消息
    for (auto& [clientId, dc] : activeDataChannels_) {
        if (dc && dc->isOpen()) {
            dc->send(message);
        }
    }
}