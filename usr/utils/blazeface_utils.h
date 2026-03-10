#ifndef _BLAZEFACE_UTILS_H_
#define _BLAZEFACE_UTILS_H_

#include "rknn_api.h"
#include "retinaface_facenet.h"

int inference_blazeface_model(rknn_app_context_t *app_ctx, object_detect_result_list *od_results);
// #include <vector>
// #include <opencv2/opencv.hpp>

// #ifndef __cplusplus
// extern "C" {
// #endif

// int blazeface_postprocess(const cv::Mat& raw_box, const cv::Mat& raw_score, std::vector<cv::Mat>& detections);

// #ifndef __cplusplus
// }
// #endif

#endif
