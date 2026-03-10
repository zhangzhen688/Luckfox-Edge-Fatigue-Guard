#include "CaptureCameraStream.h"
#include "ollama_client.h"
#include <thread>
#include <iostream>

#define MAXLEN (MAX_RTP_PACKET_LENGTH - 100)

const char *IP = "127.0.0.1";

/**
 * @brief 查找 H.264 起始码 (0x000001)
 * @param buf 数据缓冲区
 * @return int 1:找到, 0:未找到
 */
static int findStartCode1(unsigned char *buf)
{
    if (buf[0] != 0 || buf[1] != 0 || buf[2] != 1) 
        return 0;
    else
        return 1;
}

/**
 * @brief 查找 H.264 起始码 (0x00000001)
 * @param buf 数据缓冲区
 * @return int 1:找到, 0:未找到
 */
static int findStartCode2(unsigned char *buf)
{
    if (buf[0] != 0 || buf[1] != 0 || buf[2] != 0 || buf[3] != 1) 
        return 0;
    else
        return 1;
}

/**
 * @brief 将 NALU 数据打包成 RTP 包并发送
 * @param serverRtpSockfd Socket 文件描述符
 * @param ip 目标 IP
 * @param port 目标端口
 * @param rtpPacket RTP 包结构指针
 * @param buf NALU 数据
 * @param len NALU 数据长度
 * @param ts 时间戳
 * @param z 是否为最后一包
 */
void naluToRtp(int serverRtpSockfd, const char *ip, int16_t port, RtpPacket *rtpPacket, unsigned char *buf, unsigned int len, uint64_t ts, bool z)
{
    int status;
    unsigned char rtpbuf[2000] = {0};
    unsigned int num = 0;
    unsigned int more = 0;
    unsigned int pi = 0;

    unsigned char nalu_header = buf[0];
    unsigned int rtplen = len - 1;

    unsigned char fu_indicator = 0;
    unsigned char fu_header = 0;

    if (rtplen <= MAXLEN)
    {
        if (z == 1)
        {
            memcpy(rtpPacket->payload, buf, len);
            rtpSendPacketOverUdp(serverRtpSockfd, ip, port, rtpPacket, len, ts, 0);
        }
        else
        {

            bool is_last_packet = (pi == num || rtplen <= MAXLEN);
            memcpy(rtpPacket->payload, buf, len);
            rtpSendPacketOverUdp(serverRtpSockfd, ip, port, rtpPacket, len, ts, is_last_packet);
        }
    }
    else
    {
        num = rtplen / MAXLEN;
        more = rtplen % MAXLEN;

        if (more == 0)
        {
            num -= 1;
            more = MAXLEN;
        }

        fu_indicator = nalu_header & 0x60;
        fu_indicator |= 0x1C;

        fu_header = nalu_header & 0x1F;

        while (pi <= num)
        {
            if (pi == 0) // 第一包
            {
                fu_header |= 0x80;  // bit 7  S
                fu_header &= ~0x40; // bit 6  E
                fu_header &= ~0x20; // bit 5  R

                rtpbuf[0] = fu_indicator;
                rtpbuf[1] = fu_header;
                memcpy(&rtpbuf[2], &buf[1], MAXLEN);
                memcpy(rtpPacket->payload, rtpbuf, MAXLEN + 2);
                bool is_last_packet = (pi == num || rtplen <= MAXLEN);
                rtpSendPacketOverUdp(serverRtpSockfd, ip, port, rtpPacket, MAXLEN + 2, ts, is_last_packet);
            }
            else if (pi == num) // 最后一包
            {
                fu_header &= ~0x80; // bit 7  S
                fu_header |= 0x40;  // bit 6  E
                fu_header &= ~0x20; // bit 5  R

                rtpbuf[0] = fu_indicator;
                rtpbuf[1] = fu_header;
                memcpy(&rtpbuf[2], &buf[1 + pi * MAXLEN], more);
                memcpy(rtpPacket->payload, rtpbuf, more + 2);
                bool is_last_packet = (pi == num || rtplen <= MAXLEN);
                rtpSendPacketOverUdp(serverRtpSockfd, ip, port, rtpPacket, more + 2, 0, is_last_packet);
            }
            else // 中间包
            {
                fu_header &= ~0x80; // bit 7  S
                fu_header &= ~0x40; // bit 6  E
                fu_header &= ~0x20; // bit 5  R

                rtpbuf[0] = fu_indicator;
                rtpbuf[1] = fu_header;
                memcpy(&rtpbuf[2], &buf[1 + pi * MAXLEN], MAXLEN);
                memcpy(rtpPacket->payload, rtpbuf, MAXLEN + 2);
                bool is_last_packet = (pi == num || rtplen <= MAXLEN);
                rtpSendPacketOverUdp(serverRtpSockfd, ip, port, rtpPacket, MAXLEN + 2, 0, is_last_packet);
            }
            pi++;
        }
    }
}

/**
 * @brief 在图像上显示姿态角信息
 * @param image 目标图像
 * @param pitch 俯仰角
 * @param yaw 偏航角
 * @param roll 翻滚角
 */
void displayPoseAngles(cv::Mat &image, double pitch, double yaw, double roll)
{
    char textBuffer[128];
    snprintf(textBuffer, sizeof(textBuffer), "P:%.1f Y:%.1f R:%.1f", pitch, yaw, roll);
    cv::putText(image, textBuffer, cv::Point(10, 30),
                cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 255, 0), 2);
}

void Application::run()
{
    // 1. 初始化模型尺寸与辅助变量
    int model_width = 640;
    int model_height = 640;
    int sX, sY, eX, eY;
    uint8_t pitchmin_num = 1;
    uint8_t yawmin_num = 1;
    uint8_t ear_num = 1;
    
    // 初始化 RTP 包
    H264RtpPacket = (RtpPacket *)malloc(50000);
    rtpHeaderInit(H264RtpPacket, 0, 0, 0, RTP_VESION, RTP_PAYLOAD_TYPE_H264, 0, 0, TEST_COMM_GetNowUs(), 42);
    
    // 创建 UDP Socket
    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    
    // 相机内参矩阵 (用于姿态绘制)
    cv::Mat camera_matrix = (cv::Mat_<double>(3, 3) << width, 0.0f, width / 2,
                             0.0f, width, height / 2,
                             0.0f, 0.0f, 1.0f);
    
    bool is_first_nalu = false;
    VIDEO_FRAME_INFO_S stViFrame;
    float scale_x = (float)width / (float)model_width;
    float scale_y = (float)height / (float)model_height;
    cv::Mat bgr;

    while (1)
    {
        h264_frame.stVFrame.u32TimeRef = H264_TimeRef++;
        h264_frame.stVFrame.u64PTS = TEST_COMM_GetNowUs();
        
        // 2. 获取视频帧 (VI Get Frame)
        s32Ret = RK_MPI_VI_GetChnFrame(0, 0, &stViFrame, -1);
        if (s32Ret == RK_SUCCESS)
        {
            void *vi_data = RK_MPI_MB_Handle2VirAddr(stViFrame.stVFrame.pMbBlk);

            // 3. 图像格式转换 (YUV420SP -> BGR) 并调整尺寸
            cv::Mat yuv420sp(height + height / 2, width, CV_8UC1, vi_data);
            cv::cvtColor(yuv420sp, bgr, cv::COLOR_YUV420sp2BGR);
            cv::resize(bgr, frame, cv::Size(width, height), 0, 0, cv::INTER_LINEAR);
            
            pthread_mutex_lock(&GlobalMutex);
            
            // 4. 绘制检测结果
            if (detect_result.count > 0)
            {
                for (int i = 0; i < detect_result.count; i++)
                {
                    object_detect_result *det_result = &(detect_result.results[i]);
                    // 坐标映射: 从模型尺度映射回原图尺度
                    sX = (int)((float)det_result->box.left * scale_x);
                    sY = (int)((float)det_result->box.top * scale_y);
                    eX = (int)((float)det_result->box.right * scale_x);
                    eY = (int)((float)det_result->box.bottom * scale_y);
                    
#if MEDIAPIPE
                    // MediaPipe 特殊处理: 扩展检测框以包含更多区域
                    int width = eX - sX;
                    int height = eY - sY;
                    float expandWidth = width * 0.25f;
                    float expandHeight = height * 0.25f;

                    int new_sX = static_cast<int>(std::round(sX - expandWidth));
                    int new_sY = static_cast<int>(std::round(sY - expandHeight));
                    int new_eX = static_cast<int>(std::round(eX + expandWidth));
                    int new_eY = static_cast<int>(std::round(eY + expandHeight));

                    new_sX = std::max(0, new_sX);
                    new_sY = std::max(0, new_sY);
                    new_eX = std::min(new_eX, bgr.cols - 1);
                    new_eY = std::min(new_eY, bgr.rows - 1);

                    int new_width = new_eX - new_sX;
                    int new_height = new_eY - new_sY;

                    if (new_width <= 0 || new_height <= 0)
                    {
                        new_sX = sX; new_sY = sY; new_eX = eX; new_eY = eY;
                        new_width = eX - sX; new_height = eY - sY;
                    }
#endif
                    // 绘制关键点
                    for (const auto &point : detect_result.landmark_xy)
                    {
#if MEDIAPIPE
                        cv::circle(frame, cv::Point(point.first * (new_width / 192.0) + new_sX, point.second * (new_height / 192.0) + new_sY), 1, cv::Scalar(0, 0, 255), -1);
#else
                        cv::circle(frame, cv::Point(point.first + sX, point.second + sY), 1, cv::Scalar(0, 0, 255), -1);
#endif
                    }

#if MEDIAPIPE
                    // MediaPipe 模式下不做姿态绘制
#else
                    // 绘制头部姿态坐标轴和角度文本
                    cv::drawFrameAxes(frame, camera_matrix, cv::Mat::zeros(4, 1, CV_32F), detect_result.rotation_vector, detect_result.translation_vector, 30, 3);
                    displayPoseAngles(frame, detect_result.pitch, detect_result.yaw, detect_result.roll);
#endif
                    // 绘制人脸检测框
                    cv::rectangle(frame, cv::Point(sX, sY), cv::Point(eX, eY), cv::Scalar(0, 255, 0), 3);
                }
                
                // 5. 业务逻辑判断 (仅非 MediaPipe 模式)
#if !MEDIAPIPE
                // 低头检测 (Pitch < PITCHMIN)
                if (detect_result.pitch < PITCHMIN)
                {
                    pitchmin_num++;
                    if(pitchmin_num >= 5){
                        pitchmin_num = 1;
                        std::string msg = "没有目视前方，人脸下垂";
                        WebRtcServer::broadcastDataMessage(msg);
                        OllamaClient::TriggerAsync(msg); // 触发 AI，逻辑封装在类内部
                    }
                }
                else{
                    pitchmin_num = 1;
                }

                // 疲劳/闭眼检测 (EAR < EARANGEL)
                if (detect_result.EAR < EARANGEL)
                {
                    ear_num++;
                    if(ear_num >= 5){
                        ear_num = 1;
                        std::string msg = "眼睛张开角度过小，打瞌睡";
                        WebRtcServer::broadcastDataMessage(msg);
                        OllamaClient::TriggerAsync(msg); // 触发 AI
                    }
                }
                else{
                    ear_num = 1;
                }

                // 注意力/转头检测 (Yaw > MAX or < MIN)
                if (detect_result.yaw > YAWMAX || detect_result.yaw < YAWMIN)
                {
                    yawmin_num++;
                    if(yawmin_num >= 5){
                        yawmin_num = 1;
                        std::string msg = "没有目视前方，注意力不集中";
                        WebRtcServer::broadcastDataMessage(msg);
                        OllamaClient::TriggerAsync(msg); // 触发 AI
                    }
                }
                else{
                    yawmin_num = 1;
                }
#endif
            }
            pthread_mutex_unlock(&GlobalMutex);
            
            // 拷贝处理后的帧数据到共享内存
            memcpy(data, frame.data, width * height * 3);
        }

        // 6. 发送视频帧进行编码 (VENC Send Frame)
        RK_MPI_VENC_SendFrame(0, &h264_frame, -1);

        // 7. 获取编码后的流 (VENC Get Stream)
        s32Ret = RK_MPI_VENC_GetStream(0, &stFrame, -1);
        if (s32Ret == RK_SUCCESS)
        {
            void *pData = RK_MPI_MB_Handle2VirAddr(stFrame.pstPack->pMbBlk);
            if (!pData)
            {
                std::cerr << "Failed to get virtual address!" << std::endl;
                return;
            }

            unsigned char *pNaluData = static_cast<unsigned char *>(pData);
            size_t data_len = stFrame.pstPack->u32Len;

            // 8. 解析 NALU 并发送 RTP 包
            std::vector<size_t> start_positions;
            bool isStartCode3Byte = findStartCode1(pNaluData); // 00 00 01
            bool isStartCode4Byte = findStartCode2(pNaluData); // 00 00 00 01
            if (!isStartCode3Byte && !isStartCode4Byte)
            {
                printf("Invalid start code!\n");
                return;
            }

            size_t start_code_len = isStartCode4Byte ? 4 : 3;
            uint8_t nal_type = pNaluData[start_code_len] & 0x1F;

            // 如果是 SPS/PPS/IDR (nal_type == 7)，可能包含多个 NALU
            if (nal_type == 7)
            {
                size_t i = 0;
                while (i <= data_len - 4)
                {
                    if (i <= data_len - 4 && findStartCode2(pNaluData + i))
                    {
                        start_positions.push_back(i);
                        i += 4;
                    }
                    else if (i <= data_len - 3 && findStartCode1(pNaluData + i))
                    {
                        start_positions.push_back(i);
                        i += 3;
                    }
                    else
                    {
                        i++;
                    }
                }

                bool z = 1;
              
                for (size_t j = 0; j < start_positions.size(); ++j)
                {
                    size_t start = start_positions[j];
                    size_t end = (j < start_positions.size() - 1)
                                     ? start_positions[j + 1] - 1
                                     : data_len - 1;

                    bool is_curr_4byte = (end - start >= 3) &&
                                         (pNaluData[start] == 0x00 &&
                                          pNaluData[start + 1] == 0x00 &&
                                          pNaluData[start + 2] == 0x00 &&
                                          pNaluData[start + 3] == 0x01);
                    size_t curr_start_len = is_curr_4byte ? 4 : 3;

                    if (j < 2) z = 1;
                    else z = 0;
                    
                    unsigned char *nal_start = pNaluData + start + curr_start_len;
                    size_t nal_length = end - start - curr_start_len + 1;
                    
                    if (!is_first_nalu)
                    {
                        naluToRtp(sockfd, IP, 6000, H264RtpPacket, nal_start, nal_length, 3000, z);
                        is_first_nalu = true;
                    }
                    else
                    {
                        naluToRtp(sockfd, IP, 6000, H264RtpPacket, nal_start, nal_length, 0, z);
                    }
                }
            }
            else
            {
                is_first_nalu = false;
                naluToRtp(sockfd, IP, 6000, H264RtpPacket, pNaluData + start_code_len, data_len - start_code_len, 3000, 0);
            }
        }

        // 9. 释放资源
        s32Ret = RK_MPI_VI_ReleaseChnFrame(0, 0, &stViFrame);
        if (s32Ret != RK_SUCCESS)
        {
            RK_LOGE("RK_MPI_VI_ReleaseChnFrame fail %x", s32Ret);
        }
        s32Ret = RK_MPI_VENC_ReleaseStream(0, &stFrame);
        if (s32Ret != RK_SUCCESS)
        {
            RK_LOGE("RK_MPI_VENC_ReleaseStream fail %x", s32Ret);
        }
    }
}

void Application::clear()
{
    detect_result.count = 0;
    detect_result.norm = 0.0f;

    // 2. 清空固定大小数组（假设 object_detect_result 有默认构造函数）
    for (int i = 0; i < 128; ++i)
    {
        detect_result.results[i] = object_detect_result(); // 使用默认构造函数重置
    }
    for (size_t i = 0; i < detect_result.landmark_xy.size(); ++i)
    {
        detect_result.landmark_xy[i] = std::make_pair(0, 0);
    }
    // 3. 释放并重置 OpenCV 矩阵
    detect_result.rotation_vector.release();
    detect_result.translation_vector.release();
    detect_result.rotation_vector = cv::Mat();
    detect_result.translation_vector = cv::Mat();

    // 4. 清空 STL 容器
    detect_result.landmark_xy.clear();
}

Application::Application(object_detect_result_list &od_results, pthread_mutex_t &mutex) : detect_result(od_results), GlobalMutex(mutex)
{

    system("RkLunch-stop.sh");
    stFrame.pstPack = (VENC_PACK_S *)malloc(sizeof(VENC_PACK_S));
    H264_TimeRef = 0;

    // Create Pool
    MB_POOL_CONFIG_S PoolCfg;
    memset(&PoolCfg, 0, sizeof(MB_POOL_CONFIG_S));
    PoolCfg.u64MBSize = width * height * 3;
    PoolCfg.u32MBCnt = 1;
    PoolCfg.enAllocType = MB_ALLOC_TYPE_DMA;
    // PoolCfg.bPreAlloc = RK_FALSE;

    src_Pool = RK_MPI_MB_CreatePool(&PoolCfg);
    printf("Create Pool success !\n");

    // Get MB from Pool
    src_Blk = RK_MPI_MB_GetMB(src_Pool, width * height * 3, RK_TRUE);
    // Build h264_frame
    h264_frame.stVFrame.u32Width = width;
    h264_frame.stVFrame.u32Height = height;
    h264_frame.stVFrame.u32VirWidth = width;
    h264_frame.stVFrame.u32VirHeight = height;
    h264_frame.stVFrame.enPixelFormat = RK_FMT_RGB888;
    h264_frame.stVFrame.u32FrameFlag = 160;
    h264_frame.stVFrame.pMbBlk = src_Blk;

    data = (unsigned char *)RK_MPI_MB_Handle2VirAddr(src_Blk);

    RK_CODEC_ID_E enCodecType = RK_VIDEO_ID_AVC;
    venc_init(0, width, height, enCodecType);
    printf("init success ! !\n");
}

Application::~Application()
{
    // 1. 释放视频帧内存块 (MB_BLK)
    // 这是 Rockchip 媒体内存接口 (MPI_MB) 的操作，用于归还借用的内存块
    RK_MPI_MB_ReleaseMB(src_Blk);
    
    // 2. 销毁内存池 (MB_POOL)
    // 释放为了存放视频帧数据而创建的专用内存池
    RK_MPI_MB_DestroyPool(src_Pool);

    // 3. 停止视频编码通道 (VENC) 接收帧
    // 在销毁通道前必须先停止接收，防止数据竞争
    RK_MPI_VENC_StopRecvFrame(0);
    
    // 4. 销毁视频编码通道
    // 释放与编码通道 0 相关的所有硬件和软件资源
    RK_MPI_VENC_DestroyChn(0);
    
    // 5. 释放标准 C 库分配的内存
    free(stFrame.pstPack);
    free(H264RtpPacket);
}
