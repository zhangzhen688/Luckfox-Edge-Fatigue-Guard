

#include <stdint.h>
#include <vector>
#include "rknn_api.h"
#include "retinaface_facenet.h"
#include <opencv2/core/core.hpp>
#include <opencv2/highgui/highgui.hpp>
#include <opencv2/imgproc/imgproc.hpp>
#include <utility>

int inference_landmark_model(rknn_app_context_t *app_ctx, std::vector<std::pair<int, int>> &landmark_xy,const cv::Mat& img);
int inference_liris_model(const cv::Mat& mat_input, rknn_app_context_t *left_app_ctx,rknn_app_context_t *right_app_ctx, std::vector<std::pair<int, int>> &landmark_xy, std::vector<std::pair<int, int>>& left_iris, std::vector<std::pair<int, int>>& right_iris);
void drawEyeContour(cv::Mat& frame, 
                   const std::vector<std::pair<int, int>>& points, 
                   const cv::Scalar& color,
                   float scaleX, float scaleY, int offsetX, int offsetY);
int inference_landmark1404_model(rknn_app_context_t *app_ctx,std::vector<std::pair<int, int>> &landmark_xy,const cv::Mat& img);