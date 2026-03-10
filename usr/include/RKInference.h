#include "../core.h"

class RKInference {
    public:
        /**
         * @brief 构造函数
         * @param mutex 全局互斥锁
         * @param result 检测结果列表引用
         * @param facedetect 人脸检测模型路径
         * @param facelandmark 人脸关键点模型路径
         */
        RKInference(pthread_mutex_t& mutex, object_detect_result_list& result, const char* facedetect, const char* facelandmark);
        
        ~RKInference();

        /**
         * @brief 主运行循环，执行人脸检测和关键点识别
         */
        void run();

    private:
        pthread_mutex_t& GlobalMutex;          // 全局互斥锁，保证多线程访问结果安全
        rknn_app_context_t rknn_app_ctx;       // 人脸检测模型上下文 (RetinaFace)
        rknn_app_context_t rknn_landmark_ctx;  // 人脸关键点模型上下文
        
        /**
         * @brief 生成检测模型的先验框 anchors
         */
        void generate_priors();
        
        std::vector<std::vector<float>> priors; // 先验框集合
        
        int width = DISP_WIDTH;    // 输入图像宽度
        int height = DISP_HEIGHT;  // 输入图像高度
        
        RK_S32 s32Ret;
        object_detect_result_list& od_results; // 引用外部的结果存储结构 

        /**
         * @brief 根据2D关键点计算头部姿态 (Pitch, Yaw, Roll)
         * @param landmarks_2D 2D关键点坐标
         * @param cam_w 摄像头宽度
         * @param cam_h 摄像头高度
         */
        void calculate_pitch_yaw_roll(const std::vector<cv::Point2f>& landmarks_2D, int cam_w=720, int cam_h=480);
};
