#include "landmark.h"




static inline float deqnt_affine_to_f32(int8_t qnt, int32_t zp, float scale) { return ((float)qnt - (float)zp) * scale; }



int inference_landmark_model(rknn_app_context_t *app_ctx,std::vector<std::pair<int, int>> &landmark_xy,const cv::Mat& img){

    int ret;
    ret = rknn_run(app_ctx->rknn_ctx, nullptr);
    if (ret < 0) {
        printf("rknn_run fail! ret=%d\n", ret);
        return -1;
    }
    uint8_t *landmark   =   (uint8_t *)(app_ctx->output_mems[0]->virt_addr);
    int scores_zp =         app_ctx->output_attrs[0].zp;    
    float scores_scale =    app_ctx->output_attrs[0].scale;

    float x=0;
    float y=0;
    for (size_t i = 0; i < 98; ++i) {

        x= deqnt_affine_to_f32(static_cast<int>(landmark[i*2]),scores_zp,scores_scale); 
        y= deqnt_affine_to_f32(static_cast<int>(landmark[i*2+1]),scores_zp,scores_scale); 
    
      
        landmark_xy[i] = std::make_pair(static_cast<int>(x*img.cols), static_cast<int>(y*img.rows));
       // printf("(landmark_xy)[%d]=%d,(*landmark_xy)[%d]=%d\n", i, x, i, y);

    }

 



    return 0;

}



int inference_landmark1404_model(rknn_app_context_t *app_ctx,std::vector<std::pair<int, int>> &landmark_xy,const cv::Mat& img){

    int ret;
    ret = rknn_run(app_ctx->rknn_ctx, nullptr);
    if (ret < 0) {
        printf("rknn_run fail! ret=%d\n", ret);
        return -1;
    }
    uint8_t *landmark   =   (uint8_t *)(app_ctx->output_mems[0]->virt_addr);
    int scores_zp =         app_ctx->output_attrs[0].zp;    
    float scores_scale =    app_ctx->output_attrs[0].scale;
    float x=0;
    float y=0;
    for (size_t i = 0; i < 468; ++i) {

        x= deqnt_affine_to_f32(static_cast<int>(landmark[i*3]),scores_zp,scores_scale); 
        y= deqnt_affine_to_f32(static_cast<int>(landmark[i*3+1]),scores_zp,scores_scale); 
 

        landmark_xy[i] = std::make_pair(static_cast<int>(x), static_cast<int>(y));
    
       
    }
    return 0;

}


static void filter_landmarks(const std::vector<std::pair<int, int>>& mat_input, cv::Mat& mat_output, int* points, int count)
{
    mat_output.create(count, 1, CV_32FC2); 

    for (int i = 0; i < count; i++) {
        int idx = points[i];
     
        mat_output.at<cv::Vec2f>(i)[0] = static_cast<float>(mat_input[idx].first);  
        mat_output.at<cv::Vec2f>(i)[1] = static_cast<float>(mat_input[idx].second); 
    }
}


void drawEyeContour(cv::Mat& frame, 
                   const std::vector<std::pair<int, int>>& points, 
                   const cv::Scalar& color,
                   float scaleX, float scaleY, int offsetX, int offsetY) {

    // 预定义的眼睛轮廓点顺序（形成闭合轮廓）
    static int eye_contour_ordered[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 15, 14, 13, 12, 11, 10, 9};
    const int contour_size = sizeof(eye_contour_ordered) / sizeof(eye_contour_ordered[0]);
    
    // 收集所有转换后的轮廓点
    std::vector<cv::Point> contour_points;
    contour_points.reserve(contour_size);
    
    // 1. 转换并收集所有轮廓点
    for (int i = 0; i < contour_size; i++) {
        int idx = eye_contour_ordered[i];
        if (idx < points.size()) {
            int x = static_cast<int>(points[idx].first * scaleX + offsetX);
            int y = static_cast<int>(points[idx].second * scaleY + offsetY);
            contour_points.push_back(cv::Point(x, y));
        }
    }
    
    // 2. 绘制眼睛轮廓线（如果至少有2个点）
    if (contour_points.size() > 1) {
        // 绘制连接所有点的线条
        for (size_t i = 0; i < contour_points.size() - 1; i++) {
            cv::line(frame, contour_points[i], contour_points[i+1], color, 1);
        }
        
        // 闭合轮廓：连接首尾点
        cv::line(frame, contour_points.front(), contour_points.back(), color, 1);
    }
}




int inference_liris_model(const cv::Mat& mat_input, rknn_app_context_t *left_app_ctx,rknn_app_context_t *right_app_ctx, std::vector<std::pair<int, int>> &landmark_xy, std::vector<std::pair<int, int>>& left_iris, std::vector<std::pair<int, int>>& right_iris){



    
    static int eye_left_contour[] = {249, 263, 362, 373, 374, 380, 381, 382, 384, 385, 386, 387, 388, 390, 398, 466};
    static int eye_right_contour[] = {7, 33, 133, 144, 145, 153, 154, 155, 157, 158, 159, 160, 161, 163, 173, 246};
    cv::Mat mat_filter_left;
    cv::Mat mat_filter_right;
    filter_landmarks(landmark_xy, mat_filter_left, eye_left_contour, sizeof(eye_left_contour) / sizeof(eye_left_contour[0]));
    filter_landmarks(landmark_xy, mat_filter_right, eye_right_contour, sizeof(eye_right_contour) / sizeof(eye_right_contour[0]));
    cv::Scalar eye_center_left = cv::mean(mat_filter_left);
    cv::Scalar eye_center_right = cv::mean(mat_filter_right);
    int x_left = (int)round(eye_center_left[0] - 32.0);
    int y_left = (int)round(eye_center_left[1] - 32.0);
    int x_right = (int)round(eye_center_right[0] - 32.0);
    int y_right = (int)round(eye_center_right[1] - 32.0);
    auto leftEye=cv::Rect(x_left, y_left, 64, 64);
    auto rightEye=cv::Rect(x_right, y_right, 64, 64);

    cv::Mat leftEyeImage = mat_input(leftEye).clone();
    cv::Mat rightEyeImage = mat_input(rightEye).clone();


    cv::imwrite("leftEyeImage.jpg",leftEyeImage);
    cv::imwrite("rightEyeImage.jpg",rightEyeImage);
    const cv::Rect originalLeftEye = leftEye;
    const cv::Rect originalRightEye = rightEye;




    float left_scale_x = originalLeftEye.width / 64.0f;
    float left_scale_y = originalLeftEye.height / 64.0f;
    float right_scale_x = originalRightEye.width / 64.0f;
    float right_scale_y = originalRightEye.height / 64.0f;

    memcpy(left_app_ctx->input_mems[0]->virt_addr, leftEyeImage.data, 64 * 64 * 3);
    memcpy(right_app_ctx->input_mems[0]->virt_addr, rightEyeImage.data, 64 * 64 * 3);
    int ret = rknn_run(left_app_ctx->rknn_ctx, nullptr);
    if (ret < 0) {
        printf("rknn_run fail for left eye! ret=%d\n", ret);
        return -1;
    }

    ret = rknn_run(right_app_ctx->rknn_ctx, nullptr);
    if (ret < 0) {
        printf("rknn_run fail for left eye! ret=%d\n", ret);
        return -1;
    }
    uint8_t *left_output = (uint8_t *)(left_app_ctx->output_mems[0]->virt_addr);
    uint8_t *right_output = (uint8_t *)(right_app_ctx->output_mems[0]->virt_addr);
    int scores_zp = left_app_ctx->output_attrs[0].zp;    
    float scores_scale = left_app_ctx->output_attrs[0].scale;

    for (size_t i = 0; i < 71; ++i) {

        float x_left= deqnt_affine_to_f32(static_cast<int>(left_output[i*3]),scores_zp,scores_scale); 
        float y_left= deqnt_affine_to_f32(static_cast<int>(left_output[i*3+1]),scores_zp,scores_scale); 
 
        float x_right= deqnt_affine_to_f32(static_cast<int>(right_output[i*3]),scores_zp,scores_scale); 
        float y_right= deqnt_affine_to_f32(static_cast<int>(right_output[i*3+1]),scores_zp,scores_scale); 



        int orig_x_left = originalLeftEye.x + static_cast<int>(x_left * left_scale_x);
        int orig_y_left = originalLeftEye.y + static_cast<int>(y_left * left_scale_y);
        int orig_x_right = originalRightEye.x + static_cast<int>(x_right * right_scale_x);
        int orig_y_right = originalRightEye.y + static_cast<int>(y_right * right_scale_y);

        left_iris[i] = std::make_pair(static_cast<int>(orig_x_left), static_cast<int>(orig_y_left));
       
        right_iris[i]= std::make_pair(static_cast<int>(orig_x_right), static_cast<int>(orig_y_right));


        // cv::circle(mat_input, cv::Point(orig_x_left, orig_y_left), 2, cv::Scalar(0, 255, 0), -1);
        // cv::circle(mat_input, cv::Point(orig_x_left, orig_y_left), 2, cv::Scalar(0, 255, 0), -1);
       
    }
   //  cv::imwrite("left_eye_with_keypoints.jpg", mat_input);
    return 0;


}




// int inference_liris_model(const cv::Mat& mat_input, rknn_app_context_t *app_ctx, std::vector<std::pair<int, int>> &landmark_xy, std::vector<std::pair<int, int>>& left_iris, std::vector<std::pair<int, int>>& right_iris) {
//     static int eye_left_contour[] = {249, 263, 362, 373, 374, 380, 381, 382, 384, 385, 386, 387, 388, 390, 398, 466};
//     static int eye_right_contour[] = {7, 33, 133, 144, 145, 153, 154, 155, 157, 158, 159, 160, 161, 163, 173, 246};

//     // 处理左眼
//     cv::Mat mat_left_filter;
//     filter_landmarks(landmark_xy, mat_left_filter, eye_left_contour, sizeof(eye_left_contour) / sizeof(eye_left_contour[0]));
//     cv::Scalar left_eye_center = cv::mean(mat_left_filter);
//     int left_x = (int)round(left_eye_center[0] -32);
//     int left_y = (int)round(left_eye_center[1] -32);
    
//     cv::Mat mat_left_eye;
//     cv::flip(mat_input(cv::Rect(left_x, left_y, 64, 64)), mat_left_eye, 1);
//     cv::imwrite("left_eye_cropped_flip.jpg", mat_left_eye);
//     // 左眼推理
//     memcpy(app_ctx->input_mems[0]->virt_addr, mat_left_eye.data, 64 * 64 * 3);
    
//     int ret = rknn_run(app_ctx->rknn_ctx, nullptr);
//     if (ret < 0) {
//         printf("rknn_run fail for left eye! ret=%d\n", ret);
//         return -1;
//     }
    
//     // 保存左眼结果
//     uint8_t *left_output = (uint8_t *)(app_ctx->output_mems[0]->virt_addr);
//     int scores_zp = app_ctx->output_attrs[0].zp;    
//     float scores_scale = app_ctx->output_attrs[0].scale;
//     float x_left=0;
//     float y_left=0;
//     for (size_t i = 0; i < 71; ++i) {

//         x_left= deqnt_affine_to_f32(static_cast<int>(left_output[i*3]),scores_zp,scores_scale); 
//         y_left= deqnt_affine_to_f32(static_cast<int>(left_output[i*3+1]),scores_zp,scores_scale); 
 

//         left_iris[i] = std::make_pair(static_cast<int>(x_left), static_cast<int>(y_left));
    
       
//     }

//     // 处理右眼
//     cv::Mat mat_right_filter;
//     filter_landmarks(landmark_xy, mat_right_filter, eye_right_contour, sizeof(eye_right_contour) / sizeof(eye_right_contour[0]));
//     cv::Scalar right_eye_center = cv::mean(mat_right_filter);
//     int right_x = (int)round(right_eye_center[0]-32.0);
//     int right_y = (int)round(right_eye_center[1]-32.0);
    
//     cv::Mat mat_right_eye;
//     mat_right_eye = mat_input(cv::Rect(right_x, right_y, 64, 64)).clone();
//     cv::imwrite("right_eye_cropped_flip.jpg", mat_right_eye);
//     // 右眼推理
//     memcpy(app_ctx->input_mems[0]->virt_addr, mat_right_eye.data, 64 * 64 * 3);
    
//     ret = rknn_run(app_ctx->rknn_ctx, nullptr);
//     if (ret < 0) {
//         printf("rknn_run fail for right eye! ret=%d\n", ret);
//         return -1;
//     }
    
//     // 保存右眼结果
//     uint8_t *right_output = (uint8_t *)(app_ctx->output_mems[0]->virt_addr);
    

//     float x_right=0;
//     float y_right=0;
//     for (size_t i = 0; i < 71; ++i) {

//         x_right= deqnt_affine_to_f32(static_cast<int>(right_output[i*3]),scores_zp,scores_scale); 
//         y_right= deqnt_affine_to_f32(static_cast<int>(right_output[i*3+1]),scores_zp,scores_scale); 
 

//         right_iris[i] = std::make_pair(static_cast<int>(x_right), static_cast<int>(x_right));
    
       
//     }
  

//     return 0; // 成功返回0
// }



// static int eye_left_contour[] = {249, 263, 362, 373, 374, 380, 381, 382, 384, 385, 386, 387, 388, 390, 398, 466};

// static int eye_right_contour[] = {7, 33, 133, 144, 145, 153, 154, 155, 157, 158, 159, 160, 161, 163, 173, 246};

// int inference_liris_model(const cv::Mat& mat_input, rknn_app_context_t *app_ctx, std::vector<std::pair<int, int>> &landmark_xy){


//     cv::Mat mat_filter;
//     cv::Mat mat_image;
//     filter_landmarks(landmark_xy, mat_filter, eye_left_contour, sizeof(eye_left_contour) / sizeof(eye_left_contour[0]));   
//     cv::Scalar eye_center = cv::mean(mat_filter);   
//     int x = (int)round(eye_center[0] - 32.0);
//     int y = (int)round(eye_center[1] - 32.0);
//     cv::flip(mat_input(cv::Rect(x, y, 64, 64)), mat_image, 1);
//     memcpy(app_ctx->input_mems[0]->virt_addr, mat_image.data, 64 * 64 * 3);



//     cv::Mat mat_filter;
//     filter_landmarks(landmark_xy, mat_filter, eye_right_contour, sizeof(eye_right_contour) / sizeof(eye_right_contour[0]));

//     cv::Scalar eye_center = cv::mean(mat_filter);
//     int x = (int)round(eye_center[0] - 32.0);
//     int y = (int)round(eye_center[1] - 32.0);
   
//     cv::Mat mat_image1;
//     mat_image1 = mat_input(cv::Rect(x, y, 64, 64)).clone();

//     int ret;
//     ret = rknn_run(app_ctx->rknn_ctx, nullptr);
//     if (ret < 0) {
//         printf("rknn_run fail! ret=%d\n", ret);
//         return -1;
//     }
//     uint8_t *liris   =   (uint8_t *)(app_ctx->output_mems[0]->virt_addr);
//     int scores_zp =         app_ctx->output_attrs[0].zp;    
//     float scores_scale =    app_ctx->output_attrs[0].scale;

//     // for (size_t i = 0; i < 468; ++i) {

//     //     x_left= deqnt_affine_to_f32(static_cast<int>(liris[i*3]),scores_zp,scores_scale); 
//     //     y_left= deqnt_affine_to_f32(static_cast<int>(liris[i*3+1]),scores_zp,scores_scale); 
 

//     // landmark_xy[i] = std::make_pair(static_cast<int>(x_left*img.cols / 192.0), static_cast<int>(y_left*img.rows /192.0));
    
       
// }

// int inference_landmark1404_MNN(){


    
//         cv::Mat image;
//         cv::resize(photo, image, cv::Size(size_w, size_h), 0, 0, cv::INTER_AREA);
//         image.convertTo(image, CV_32F);
//         image = image / 255.0;
//         std::vector<std::vector<cv::Mat>> nChannels;
//         std::vector<cv::Mat> rgbChannels(3);
//         cv::split(image, rgbChannels);
//         nChannels.push_back(rgbChannels); //  NHWC  转NCHW
//         void* pvData = malloc(1 * 3 * size_w * size_w * sizeof(float));
//         if (pvData == nullptr) {
//             printf("error");
//         }
//         int nPlaneSize = size_w * size_w;
//         for (int c = 0; c < 3; ++c)
//     {
//          cv::Mat matPlane = nChannels[0][c];
//         memcpy((float*)(pvData)+c * nPlaneSize,
//         matPlane.data, nPlaneSize * sizeof(float));
//     }
//     auto nchwTensor = new Tensor(input, Tensor::CAFFE);
//     ::memcpy(nchwTensor->host<float>(), pvData, size_w * size_h * 3 * sizeof(float));
//     input->copyFromHostTensor(nchwTensor);
//     delete nchwTensor;
//     free(pvData);
//     pvData = NULL;
// }