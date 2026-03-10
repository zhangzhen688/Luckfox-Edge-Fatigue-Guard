#include <iostream>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>
#include <string>
#include <vector>

// Note: In a real scenario, use nlohmann/json for robust parsing.
// Here we do simple string matching or assume we link against the project's json lib.
// For the standalone simulation, we'll keep it simple or try to include the json header.
#include "../../include/nlohmann/json.hpp" // Adjust path as needed

using json = nlohmann::json;

const std::string FIFO_PATH = "/tmp/car_action_pipe";

int main() {
    std::cout << "[Daemon] Starting Action Daemon..." << std::endl;

    // 1. Create FIFO if not exists
    if (access(FIFO_PATH.c_str(), F_OK) == -1) {
        if (mkfifo(FIFO_PATH.c_str(), 0666) != 0) {
            perror("mkfifo");
            return 1;
        }
        std::cout << "[Daemon] Created FIFO: " << FIFO_PATH << std::endl;
    }

    std::cout << "[Daemon] Waiting for commands on " << FIFO_PATH << "..." << std::endl;

    while (true) {
        // 2. Open FIFO for Reading
        // Open blocks until a writer opens it, unless O_NONBLOCK is used.
        // We want blocking behavior here for a simple daemon.
        int fd = open(FIFO_PATH.c_str(), O_RDONLY);
        if (fd == -1) {
            perror("open");
            sleep(1);
            continue;
        }

        char buffer[1024];
        ssize_t bytesRead = read(fd, buffer, sizeof(buffer) - 1);
        
        if (bytesRead > 0) {
            buffer[bytesRead] = '\0';
            std::string msg(buffer);
            std::cout << "[Daemon] Received: " << msg << std::endl;
            
            try {
                auto j = json::parse(msg);
                if (j.contains("action")) {
                    std::string action = j["action"];
                    std::string reason = j.value("reason", "No reason");
                    
                    std::cout << "\n>>> EXECUTING ACTION: [" << action << "] <<<" << std::endl;
                    std::cout << "    Reason: " << reason << std::endl;
                    
                    if (action == "OPEN_WINDOW") {
                        std::cout << "    -> Hardware: Window Motor ACTIVATE (Level 50%)" << std::endl;
                        system("espeak -v zh '正在打开车窗' &");
                    } else if (action == "PLAY_MUSIC") {
                        std::cout << "    -> Hardware: Audio Player START (Rock.mp3)" << std::endl;
                        system("espeak -v zh '正在播放音乐' &");
                    } else if (action == "TURN_ON_FAN") {
                        std::cout << "    -> Hardware: Fan Relay ON" << std::endl;
                        system("espeak -v zh '正在开启风扇' &");
                    } else if (action == "VOICE_ALERT" || action == "语音提醒") {
                        std::cout << "    -> Hardware: TTS Alert" << std::endl;
                        // Speak the reason directly
                        std::string cmd = "espeak -v zh '" + reason + "' &";
                        system(cmd.c_str());
                    }
                    std::cout << "------------------------------------------\n" << std::endl;
                }
            } catch (const std::exception& e) {
                std::cerr << "[Daemon] JSON Parse Error: " << e.what() << std::endl;
            }
        }
        
        // Use EOF (writer closed) to loop back and wait for next connection
        // In FIFO, when writer closes, read returns 0 (EOF).
        close(fd);
    }

    return 0;
}
