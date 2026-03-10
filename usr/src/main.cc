#include "CaptureCameraStream.h"
#include "RKInference.h"
#include "webrtc.h"
#include "httpservers.h"

pthread_mutex_t mutex;
char* retina_model_path;
char* face_model_path;
char* landmark_model_path;
char* image_path;
object_detect_result_list od_results;

static void* RetinaProcessBuffer(void *arg) {

	#if MEDIAPIPE
		const char* facelandmark ="./model/facemesh.opt.rknn";
	#else
		const char* facelandmark ="./model/pfld.rknn";
	#endif

	#if  RETINAFACE
		const char* facedetect ="./model/retinaface.rknn";
	#endif

 	RKInference rk_thread(mutex, od_results, facedetect, facelandmark);
 	rk_thread.run();
	
	return nullptr;
 }

static void* VideoBuffer(void *arg) {
	 Application app(od_results,mutex);
	 app.run();
	 return nullptr;
}

void RkmpiInit()
{
	RK_BOOL multi_sensor = RK_FALSE;	
	const char *iq_dir = "/etc/iqfiles";
	rk_aiq_working_mode_t hdr_mode = RK_AIQ_WORKING_MODE_NORMAL;
	// [1] ISP (Image Signal Processor) 初始化
    // 加载摄像头 IQ(Image Quality) 调优文件，启动3A算法(自动曝光/白平衡/对焦)
	SAMPLE_COMM_ISP_Init(0, hdr_mode, multi_sensor, iq_dir);
	SAMPLE_COMM_ISP_Run(0);

	// [2] MPI (Media Process Interface) 系统初始化
    // 初始化 Rockchip 媒体系统，分配内存和资源
	if (RK_MPI_SYS_Init() != RK_SUCCESS) {
		RK_LOGE("rk mpi sys init fail!");
		return;
	}
	// [3] VI (Video Input) 模块初始化
    // 初始化视频设备，配置 MIPI 接口等物理层
	vi_dev_init();
    // 初始化 VI 通道 0，设置分辨率 720x480 (通常用于主码流或特定处理)
	vi_chn_init(0, 720, 480);
    // 初始化 VI 通道 1，设置分辨率 720x480 (通常作为第二路输出，如给 AI 或 推流)
	vi_chn_init(1, 720, 480);
}

static void* DataBroadcast(void *arg) {
    while(1) {
        usleep(300000); // 300ms

        pthread_mutex_lock(&mutex);
        
        json j;
        j["type"] = "data";
        j["pitch"] = od_results.pitch;
        j["yaw"] = od_results.yaw;
        j["roll"] = od_results.roll;
        j["ear"] = od_results.EAR;
        
        std::vector<std::vector<int>> visible_landmarks;
        if (!od_results.display_landmarks.empty()) {
             for (const auto& p : od_results.display_landmarks) {
                visible_landmarks.push_back({p.first, p.second});
            }
        }
        j["landmarks"] = visible_landmarks;

        pthread_mutex_unlock(&mutex);

        std::string json_str = j.dump();
        WebRtcServer::broadcastDataMessage(json_str);
    }
    return nullptr;
}

int  main (){
	//初始化 od_results
	od_results.count=0;
	#if MEDIAPIPE
		od_results.landmark_xy.resize(468);
	#else
		od_results.landmark_xy.resize(98);
	#endif
	od_results.rotation_vector =cv::Mat::zeros(3, 1, CV_64F);
    od_results.translation_vector  =cv::Mat::zeros(3, 1, CV_64F);
	
	system("RkLunch-stop.sh");
    // 初始化 Rockchip MPI 系统 (VI, ISP等)
	RkmpiInit();

    // 配置并启动 WebRTC 信令服务器 (WebSocket)
	WebRtcServer::Configuration serverConfig;
	serverConfig.port = 4000;
	serverConfig.bindAddress = "0.0.0.0";
	WebRtcServer server(serverConfig);
	server.handleClientConnection();
	
    // 初始化 HTTP 服务器 (用于提供网页前端)
    HttpServer http_server;
    http_server.Start(8000);

	if (pthread_mutex_init(&mutex, NULL)!= 0) {
        std::cerr << "Mutex initialization failed" << std::endl;
        return 1;
    }	

    // 启动视频采集与处理线程
    // 这个线程负责: VI读取 -> VENC编码 -> UDP发送给WebRTC
	pthread_t video_thread;
 	if (pthread_create(&video_thread, NULL, VideoBuffer, NULL)!= 0) {
        std::cerr << "Thread creation failed for video_thread" << std::endl;
        return 1;
    }
	
    // 启动 AI 推理线程 (RetinaFace/MediaPipe)
    // 这个线程负责: 从全局 buffer 拿图 -> NPU 推理 -> 更新检测结果
	pthread_t retina_thread;
    if (pthread_create(&retina_thread, NULL, RetinaProcessBuffer, NULL)!= 0) {
        std::cerr << "Thread creation failed for retina_thread" << std::endl;
        return 1;
    }

    // 启动数据广播线程 (通过 DataChannel 发送 AI 结果)
    pthread_t broadcast_thread;
    if (pthread_create(&broadcast_thread, NULL, DataBroadcast, NULL)!= 0) {
        std::cerr << "Thread creation failed for broadcast_thread" << std::endl;
    }

	// HTTP 服务器轮询
	while(1){
		http_server.Poll(1000);
	}

	pthread_join(video_thread, NULL);
	pthread_join(retina_thread, NULL);

	RK_MPI_VI_DisableChn(0, 1);
	RK_MPI_VI_DisableChn(0, 0);
	RK_MPI_VI_DisableDev(0);
	SAMPLE_COMM_ISP_Stop(0);
	RK_MPI_SYS_Exit();
	return 0;
}