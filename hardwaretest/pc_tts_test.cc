#include <iostream>
#include <vector>
#include <string>
#include <cstdlib> // system()
#include "nlohmann/json.hpp" // 使用项目中的 json 库

using json = nlohmann::json;

// 模拟的 AI 响应数据 (中文)
const std::vector<std::string> MOCK_DATA = {
    R"({"action": "open_windows", "reason": "检测到驾驶员疲劳，正在打开车窗通风。"})",
    R"({"action": "play_music", "reason": "检测到驾驶员分心，为您播放提神音乐。"})",
    R"({"action": "voice_alert", "reason": "长时间闭眼，请注意行车安全！"})"
};

int main() {
    std::cout << "[PC TTS Test] Starting simulation (Chinese)..." << std::endl;

    for (const auto& raw_msg : MOCK_DATA) {
        std::cout << "\n--------------------------------------------------" << std::endl;
        std::cout << "Processing: " << raw_msg << std::endl;

        try {
            // 1. 解析 JSON
            auto j = json::parse(raw_msg);
            std::string action = j.value("action", "Unknown Action");
            std::string reason = j.value("reason", "No reason provided");

            // 2. 构造播报文本
            std::string tts_text = "安全提醒。" + reason;

            // 3. 调用 Edge-TTS 命令
            // 使用绝对路径，因为 ~/.local/bin 可能不在 PATH 中
            std::string mp3_file = "/tmp/alert.mp3";
            std::string command = "/home/zhang/.local/bin/edge-tts --text \"" + tts_text + "\" --voice zh-CN-XiaoxiaoNeural --write-media " + mp3_file + " && mpv " + mp3_file;
            
            std::cout << "[CMD] Using Edge-TTS..." << std::endl;
            
            // 执行命令
            int result = system(command.c_str());
            if (result != 0) {
                // 如果第一次失败，尝试直接使用 edge-tts (万一用户修复了 PATH)
                std::cerr << "Absolute path failed, trying relative..." << std::endl;
                std::string fallback = "edge-tts --text \"" + tts_text + "\" --voice zh-CN-XiaoxiaoNeural --write-media " + mp3_file + " && mpv " + mp3_file;
                 system(fallback.c_str());
            }

        } catch (const std::exception& e) {
            std::cerr << "Error parsing JSON: " << e.what() << std::endl;
        }
        
        // 模拟间隔
        // std::this_thread::sleep_for(std::chrono::seconds(2)); 
    }

    std::cout << "\n[PC TTS Test] Simulation finished." << std::endl;
    return 0;
}
