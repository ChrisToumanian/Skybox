#pragma once
#include <string>
#include <memory>

namespace skybox {
// Owned by the process, outside the lifetime of a single server instance.
class Console {
    struct Window;
    std::unique_ptr<Window> window;
public:
    static int viewer();
    explicit Console(bool headless);
    ~Console();
    void log(const std::string& message);
    std::string input();
    std::string command();
    void show();
};
} // namespace skybox
