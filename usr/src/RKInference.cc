#include "RKInference.h"

// 计算两个点之间的欧几里得距离
float euclidean_distance(const std::pair<int, int >& p1, const std::pair<int, int>& p2) {
    float dx = p2.first - p1.first;
    float dy = p2.second - p1.second;
    return sqrt(dx * dx + dy * dy);
}


// 从文件加载标准 3D 人脸模型关键点
static std::vector<cv::Point3f> get_full_model_points(const std::string& filename = "./assets/.model.txt") {
    std::vector<float> model_points;
	std::vector<cv::Point3f> landmark_3d;
    std::ifstream file(filename);
    
    // 打开文件读取点数据
    if (file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
            try {
                float value = std::stof(line);  
                model_points.push_back(value);  
            } catch (const std::invalid_argument& ia) {
                std::cerr << "无效的参数: " << ia.what() << std::endl;
            } catch (const std::out_of_range& oor) {
                std::cerr << "数值超出范围: " << oor.what() << std::endl;
            }
        }
        file.close();
    } else {
        std::cerr << "无法打开文件！" << std::endl;
		 return landmark_3d;
    }

    // 检查数据完整性 (x, y, z)
	if (model_points.size() % 3 != 0) {
        std::cerr << "数据点数量不是3的倍数,可能存在格式错误。" << std::endl;
        return landmark_3d; // 如果数据点数量不是3的倍数，返回空的landmark_3d向量
    }
    
    // 构建 3D 点向量
    for (size_t i = 0; i < model_points.size()/3; i ++) {
        // 模型文件格式假设为：所有x坐标，接着所有y坐标，接着所有z坐标
        // 且 z 坐标进行了反转
        cv::Point3f point(model_points[i], model_points[i+68], -1*model_points[i+136]);
        landmark_3d.push_back(point);
    }
    return landmark_3d;
}



// 生成 Anchor Box (先验框)
void  RKInference::generate_priors(){
    // 特征图数量
    int num_featuremap = 4;
    std::vector<int> w_h_list;
    std::vector<std::vector<float>> featuremap_size;
    std::vector<std::vector<float>> shrinkage_size;
    
    // 不同尺度下的 Anchor box 基础大小
    const std::vector<std::vector<float>> min_boxes = {
            {10.0f,  16.0f,  24.0f},
            {32.0f,  48.0f},
            {64.0f,  96.0f},
            {128.0f, 192.0f, 256.0f}};
            
    int in_w = 320;
    int in_h = 240;
    w_h_list = {in_w, in_h};
  
    const std::vector<float> strides = {8.0, 16.0, 32.0, 64.0};   

    // 计算每个 stride 下的特征图大小
    for (auto size : w_h_list) {
        std::vector<float> fm_item;
        for (float stride : strides) {
            fm_item.push_back(ceil(size / stride));
        }
        featuremap_size.push_back(fm_item);
    }

    for (auto size : w_h_list) {
        shrinkage_size.push_back(strides);
    }

    // 遍历所有特征层，生成对应的先验框
    for (int index = 0; index < num_featuremap; index++) {
        float scale_w = in_w / shrinkage_size[0][index];
        float scale_h = in_h / shrinkage_size[1][index];
        for (int j = 0; j < featuremap_size[1][index]; j++) {
            for (int i = 0; i < featuremap_size[0][index]; i++) {
                float x_center = (i + 0.5) / scale_w;
                float y_center = (j + 0.5) / scale_h;

                for (float k : min_boxes[index]) {
                    float w = k / in_w;
                    float h = k / in_h;
                    priors.push_back({clip(x_center, 1), clip(y_center, 1), clip(w, 1), clip(h, 1)});
                }
            }
        }
    }
}


RKInference::RKInference(pthread_mutex_t& mutex, object_detect_result_list& result, const char* facedetect, const char* facelandmark) : GlobalMutex(mutex), od_results(result) {
    // 1. 初始化 rknn_app_context_t 结构体变量，清零内存
    memset(&rknn_landmark_ctx, 0, sizeof(rknn_app_context_t));
    memset(&rknn_app_ctx, 0, sizeof(rknn_app_context_t));
   
    // 2. 初始化人脸关键点模型 (Landmark Model)
    if (init_ai_model(facelandmark, &rknn_landmark_ctx) != RK_SUCCESS) {
        RK_LOGE("rknn landmark model init fail!");
        return;
    }

    // 3. 初始化人脸检测模型 (Face Detection Model)
    if (init_ai_model(facedetect, &rknn_app_ctx) != RK_SUCCESS) {
        RK_LOGE("rknn face detect model init fail!");
        return;
    }

    // 4. 生成先验框 (Priors)
    generate_priors();
}

// 计算头部姿态 (Pitch, Yaw, Roll)
void RKInference::calculate_pitch_yaw_roll(const std::vector<cv::Point2f>& landmarks_2D, int cam_w, int cam_h){

    // Lambda: 提取用于姿态估计的特定关键点
    auto ExtractSpecificPoints = [=](const std::vector<cv::Point2f>& landmarks_2D) {
        // 选取的关键点索引，对应 Mediapipe/Retinaface 的特定特征点
        std::vector<int> trackedPoints = {0, 2, 4, 6, 8, 10, 12, 14, 15, 17, 19, 21, 23, 25, 27, 29, 31, 33, 34, 35, 36, 37, 50, 43, 44, 45, 46, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 63, 64, 65, 67, 68, 69, 71, 72, 73, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95};
        std::vector<cv::Point2f> result;

        for (int index : trackedPoints) {
            if (index < landmarks_2D.size()) { 
                result.push_back(landmarks_2D[index]);
            } else {
                std::cerr << "Index " << index << " is out of range for landmarks_2D." << std::endl;
            }
        }
        return result;
    };

    std::vector<cv::Point3f> points_3d; 
    if (landmarks_2D.empty()) {
        std::cerr << "landmarks_2D is None" << std::endl;
        return;
    }

    // 1. 设置相机参数
    // 假设 focal_length = image_width (近似值)
	float focal_length = cam_w;
	float center_x = cam_w / 2;
	float center_y = cam_h / 2;
    cv::Mat camera_matrix = (cv::Mat_<double>(3, 3) << focal_length, 0.0f, center_x,
                                                 0.0f, focal_length, center_y,
                                                 0.0f, 0.0f, 1.0f);
    
    // 畸变系数 (Distortion Coefficients) - 假设无畸变或已校正
    cv::Mat camera_distortion = cv::Mat::zeros(4, 1, CV_32F);
    
    // 2. 初始化旋转和平移向量
	cv::Mat r_vec(3, 1, CV_64F);
    r_vec.at<double>(0, 0) = 0.01891013;
    r_vec.at<double>(1, 0) = 0.08560084;
    r_vec.at<double>(2, 0) = -3.14392813;
    
    cv::Mat t_vec(3, 1, CV_64F);
    t_vec.at<double>(0, 0) = -14.97821226;
    t_vec.at<double>(1, 0) = -10.62040383;
    t_vec.at<double>(2, 0) = -2053.03596872;

    // 3. 获取标准 3D 人脸模型点
	points_3d = get_full_model_points();
   
    // 4. 提取对应的 2D 关键点
    std::vector<cv::Point2f> landmarks_2D_mat = ExtractSpecificPoints(landmarks_2D);

    // 5. 求解 PnP 问题
    // 使用迭代法 (cv::solvePnP default) 求解旋转向量 r_vec 和平移向量 t_vec
    cv::solvePnP(points_3d, landmarks_2D_mat, camera_matrix, camera_distortion, r_vec, t_vec, 1);
	
    // 保存 PnP 计算结果
	od_results.rotation_vector = r_vec;
	od_results.translation_vector = t_vec;

    // 6. 计算欧拉角 (Euler Angles)
    cv::Mat R; 
    cv::Rodrigues(r_vec, R); // 将旋转向量转换为旋转矩阵
    
    double r00 = R.at<double>(0, 0), r01 = R.at<double>(0, 1), r02 = R.at<double>(0, 2);
    double r10 = R.at<double>(1, 0), r11 = R.at<double>(1, 1), r12 = R.at<double>(1, 2);
    double r20 = R.at<double>(2, 0), r21 = R.at<double>(2, 1), r22 = R.at<double>(2, 2);

    double pitch = std::asin(r21);
    double yaw, roll;
   
    // 处理万向节死锁 (Gimbal Lock) 附近的情况
    if (std::abs(std::cos(pitch)) > 1e-7) {
        yaw = std::atan2(-r20, r22);    
        roll = std::atan2(-r10, r11);   
    } else {
        roll = 0;
        yaw = std::atan2(r02, r00);
    }
    
    // 转换为角度 (Convert Radians to Degrees)
    pitch = pitch * 180 / CV_PI;
    yaw = yaw * 180 / CV_PI;
    roll = roll * 180 / CV_PI;
    
    // 7. 保存最终姿态角
    od_results.pitch = pitch;
    od_results.yaw = yaw;
    od_results.roll = roll;
}


// 核心推理循环
void RKInference::run(){
    int frame_counter = 1;
    int sX,sY,eX,eY;  
    
    // Lambda: 转换 landmark 坐标到原始图像坐标系
    auto convertToPoint2fVector = [=](const std::vector<std::pair<int, int>> landmark_xy, int x, int y){
         std::vector<cv::Point2f> result;
        for (const auto& p : landmark_xy) {
            result.push_back(cv::Point2f(static_cast<float>(p.first + x), static_cast<float>(p.second + y)));
        }
        return result;
    };

    VIDEO_FRAME_INFO_S stViFrame;
    float* out_fp32 = (float*)malloc(sizeof(float) * 128); 
    
    // 模型输入分辨率 (RetinaFace)
    int model_height = 640;
    int model_width = 640;
  
    // 关键点模型输入分辨率
    #if MEDIAPIPE
        int landmark_height = 192;
        int landmark_width = 192;
    #else
        int landmark_height = 112;
        int landmark_width = 112;
    #endif

    // 计算缩放比例 (Input Image -> Model Input)
    float scale_x = (float)width / (float)model_width;  
    float scale_y = (float)height / (float)model_height;  

    // 无限循环进行推理
    while(1){
        // 步骤 1: 获取摄像头帧数据
		s32Ret = RK_MPI_VI_GetChnFrame(0, 1, &stViFrame, -1);
		if(s32Ret == RK_SUCCESS)
		{
            // 步骤 2: 获取虚拟地址
			void *vi_data = RK_MPI_MB_Handle2VirAddr(stViFrame.stVFrame.pMbBlk);
            
            // 处理 Stride 对齐
            int stride = stViFrame.stVFrame.u32VirWidth;
            if (stride == 0) stride = width; 

            // 步骤 3: 格式转换 (YUV -> BGR)
			cv::Mat yuv420sp(height + height / 2, stride, CV_8UC1, vi_data);
			cv::Mat bgr(height, width, CV_8UC3);			
			cv::Mat model_bgr(model_height, model_width, CV_8UC3);			
			
            if (stride != width) {
                // 如果存在 stride 对齐，先转换带 stride 的图，再裁剪
                cv::Mat bgr_strided(height, stride, CV_8UC3);
                cv::cvtColor(yuv420sp, bgr_strided, cv::COLOR_YUV420sp2BGR);
                bgr = bgr_strided(cv::Rect(0, 0, width, height)).clone();
            } else {
			    cv::cvtColor(yuv420sp, bgr, cv::COLOR_YUV420sp2BGR);
            }

            // 步骤 4: 缩放图像以匹配检测模型输入
			cv::resize(bgr, model_bgr, cv::Size(model_width, model_height), 0, 0, cv::INTER_LINEAR);  
            pthread_mutex_lock(&GlobalMutex); 
            // 拷贝图像数据到 NPU 输入内存
			memcpy(rknn_app_ctx.input_mems[0]->virt_addr, model_bgr.data, model_width * model_height * 3);

            // 步骤 5: 运行人脸检测模型 (RetinaFace)
            // 每 5 帧运行一次检测，提高性能
            if(frame_counter >= 5){
                inference_retinaface_model(&rknn_app_ctx, &od_results);
                frame_counter = 1; 
            }
		
            frame_counter++;
            
            // 步骤 6: 处理检测结果
			for(int i = 0; i < od_results.count; i++)
			{					
				if(od_results.count >= 1)
				{
					object_detect_result *det_result = &(od_results.results[i]);
                    // 映射回原图坐标
					sX = (int)((float)det_result->box.left 	 * scale_x);	
					sY = (int)((float)det_result->box.top 	 * scale_y);	
					eX = (int)((float)det_result->box.right  * scale_x);	
					eY = (int)((float)det_result->box.bottom * scale_y);	

                    // 边界保护 (Clamping)
                    sX = std::max(0, std::min(sX, width - 1));
                    sY = std::max(0, std::min(sY, height - 1));
                    eX = std::max(0, std::min(eX, width - 1));
                    eY = std::max(0, std::min(eY, height - 1));

                    if (eX <= sX || eY <= sY) {
                         continue; 
                    }

                  //  printf("%d %d %d %d\n",sX,sY,eX,eY);

                // 步骤 7: 裁剪人脸区域
                #if MEDIAPIPE
                    int box_w = eX - sX;
                    int box_h = eY - sY;


                    float expandWidth = box_w * 0.25f;
                    float expandHeight = box_h * 0.25f;

                    // 扩大 RO I区域以包含更多头部信息 (Mediapipe 需要)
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


                    if(new_width <= 0 || new_height <= 0) {
                        new_sX = sX;
                        new_sY = sY;
                        new_width = eX - sX;
                        new_height = eY - sY;
                    }
                    cv::Rect roiRect(new_sX, new_sY, new_width, new_height);
                #else
                    
					cv::Rect roiRect(sX, sY, eX - sX, eY - sY);
                #endif
					cv::Mat landmark_mat = bgr(roiRect);
     
                    // 步骤 8: 运行关键点检测模型
		    		cv::Mat landmark_input(landmark_height, landmark_width, CV_8UC3);
					cv::resize(landmark_mat, landmark_input, cv::Size(landmark_height ,landmark_width), 0, 0, cv::INTER_LINEAR);
					memcpy(rknn_landmark_ctx.input_mems[0]->virt_addr, landmark_input.data, landmark_height * landmark_width * 3);

                #if MEDIAPIPE
					inference_landmark1404_model(&rknn_landmark_ctx,od_results.landmark_xy,landmark_mat);
                    
                    od_results.display_landmarks.clear();

                    for (auto& point : od_results.landmark_xy) {
                        point.first += new_sX;
                        point.second += new_sY;
                        od_results.display_landmarks.push_back({point.first, point.second});
                    }
                    
                    // 步骤 9: 计算姿态角
                    std::vector<cv::Point2f> landmarks_2D;
                    for(const auto& p : od_results.landmark_xy) {
                        landmarks_2D.push_back(cv::Point2f((float)p.first, (float)p.second));
                    }
                    calculate_pitch_yaw_roll(landmarks_2D, width, height);
                  
                #else 
                    inference_landmark_model(&rknn_landmark_ctx ,od_results.landmark_xy,landmark_mat);
                    std::vector<cv::Point2f> landmarks_2D=convertToPoint2fVector(od_results.landmark_xy,sX,sY);
					calculate_pitch_yaw_roll(landmarks_2D,width,height);
                    
                    // 更新显示用的关键点
                    od_results.display_landmarks.clear();
                    for(const auto& p : landmarks_2D) {
                        od_results.display_landmarks.push_back({(int)p.x, (int)p.y});
                    }

                    auto& lm = od_results.landmark_xy; 

                    float left_eye_v1 = euclidean_distance(lm[61], lm[67]);
                    float left_eye_v2 = euclidean_distance(lm[63], lm[65]);
                    float left_eye_h = euclidean_distance(lm[60], lm[64]);

                    if (left_eye_h < 1e-5) left_eye_h = 1e-5; // 避免除零
                    float left_eye = (left_eye_v1 + left_eye_v2) / (2.0f * left_eye_h);

                    float right_eye_v1 = euclidean_distance(lm[69], lm[75]);
                    float right_eye_v2 = euclidean_distance(lm[71], lm[73]);
                    float right_eye_h = euclidean_distance(lm[68], lm[72]); 

                    if (right_eye_h < 1e-5) right_eye_h = 1e-5; // 避免除零
                    float right_eye = (right_eye_v1 + right_eye_v2) / (2.0f * right_eye_h);

                    od_results.EAR = (left_eye + right_eye) / 2.0f;
                #endif
				
				}
			}
            pthread_mutex_unlock(&GlobalMutex);	
		}
        // 步骤 10: 释放帧缓存
		s32Ret = RK_MPI_VI_ReleaseChnFrame(0, 1, &stViFrame);
		if (s32Ret != RK_SUCCESS) {
			RK_LOGE("RK_MPI_VI_ReleaseChnFrame fail %x", s32Ret);
		}
	}

    free(out_fp32);
}

RKInference::~RKInference(){
    release_retinaface_model(&rknn_app_ctx);	
	release_retinaface_model(&rknn_landmark_ctx);
}
