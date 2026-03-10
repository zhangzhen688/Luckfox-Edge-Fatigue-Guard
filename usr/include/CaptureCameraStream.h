#include "../core.h"
#include "RTP.h"
#include "webrtc.h"



const string SSRC = "42";
const int FRAME_RATE = 15;
const int MTU_SIZE = 1500;
const int MAX_RTP_PACKET_LENGTH = 1400;

class Application {
public:
    /**
     * @brief 构造函数
     * @param od_results 对象检测结果列表引用
     * @param mutex 全局互斥锁
     */
    Application(object_detect_result_list& od_results, pthread_mutex_t& mutex);
    
    ~Application();

    /**
     * @brief 主运行函数，处理视频流捕获、处理、编码和传输
     */
    void run();

    int width = DISP_WIDTH;    // 视频帧宽度
    int height = DISP_HEIGHT;   // 视频帧高度

private:
    /**
     * @brief 清理检测结果数据
     */
    void clear();

    RtpPacket *H264RtpPacket;                   // RTP 数据包结构
    object_detect_result_list& detect_result;   // 检测结果引用
    VIDEO_FRAME_INFO_S h264_frame;              // H.264 编码帧信息
    RK_S32 s32Ret = 0;                          // RK API 返回值
    VENC_STREAM_S stFrame;                      // 编码流结构
    
    // rtsp_session_handle g_rtsp_session;      // [已移除] 未使用的 RTSP 会话句柄
    // rtsp_demo_handle g_rtsplive = NULL;      // [已移除] 未使用的 RTSP Demo 句柄
    
    cv::Mat frame;                              // OpenCV 图像帧 (用于绘制)
    pthread_mutex_t& GlobalMutex;               // 全局互斥锁
    MB_BLK src_Blk;                             // 内存块句柄
    MB_POOL src_Pool;                           // 内存池句柄
    RK_U32 H264_TimeRef;                        // H.264 时间参考
    unsigned char *data;                        // 视频数据指针
};