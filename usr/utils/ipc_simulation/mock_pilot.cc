#include <iostream>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>
#include <string>
#include <thread>
#include <chrono>
#include <vector>
#include <cstdlib>
#include <ctime>

// Simple mock producer to simulate the Luckfox Main App's decision making

const std::string FIFO_PATH = "/tmp/car_action_pipe";

struct MockDecision {
    std::string action;
    std::string reason;
};

std::vector<MockDecision> decisions = {
    {"OPEN_WINDOW", "Detection of prolonged eye closure"},
    {"PLAY_MUSIC", "Driver yawning frequency high"},
    {"TURN_ON_FAN", "Facial temperature high (simulated)"},
    {"VOICE_ALERT", "Distraction detected"}
};

int main() {
    std::srand(std::time(nullptr));
    std::cout << "[Pilot] Starting Mock Pilot (Producer)..." << std::endl;

    while (true) {
        // Simulate "Processing" time
        std::cout << "[Pilot] Monitoring driver state..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(3));

        // Randomly decide to trigger an action
        int idx = std::rand() % decisions.size();
        MockDecision decision = decisions[idx];

        std::string json_msg = "{\"action\": \"" + decision.action + "\", \"reason\": \"" + decision.reason + "\", \"timestamp\": " + std::to_string(std::time(nullptr)) + "}";

        std::cout << "[Pilot] Decision made: " << decision.action << ". Sending to IPC..." << std::endl;

        // Open FIFO for writing
        int fd = open(FIFO_PATH.c_str(), O_WRONLY);
        if (fd == -1) {
            std::cerr << "[Pilot] Failed to open pipe. Is the daemon running?" << std::endl;
        } else {
            write(fd, json_msg.c_str(), json_msg.length());
            close(fd);
            std::cout << "[Pilot] Sent." << std::endl;
        }
        
        std::cout << "------------------------------------------" << std::endl;
    }

    return 0;
}
