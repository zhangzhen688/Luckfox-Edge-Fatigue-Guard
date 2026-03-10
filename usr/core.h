#include <sstream>
#include <iomanip>  
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/poll.h>
#include <time.h>
#include <unistd.h>
#include <vector>
#include "mongoose.h"
#include <string>
#include <fstream>
#include "rtsp_demo.h"
#include "luckfox_mpi.h"
#include "retinaface_facenet.h"
#include "landmark.h"
#include <opencv2/core/core.hpp>
#include <opencv2/highgui/highgui.hpp>
#include <opencv2/imgproc/imgproc.hpp>
#include <opencv2/calib3d.hpp> 
#include <string.h>
#include <iostream>
#include "rtc/rtc.hpp"
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>
#include <unordered_map>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include "blazeface_utils.h"

#define MEDIAPIPE       0
#define RETINAFACE      1
#define EARANGEL        0.2
#define PITCHMAX        25
#define PITCHMIN        -4.5
#define YAWMAX          20
#define YAWMIN          -20
#define DISP_WIDTH      720
#define DISP_HEIGHT     480