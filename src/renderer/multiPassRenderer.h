#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "backend/backend.h"
#include "core/preset.h"
#include "core/moduleLoader.h"

namespace kaisei::renderer {

struct RenderPass {
    uint32_t program;
    std::string moduleName;
};

class MultiPassRenderer {
public:
    MultiPassRenderer(backend::Backend& backend, core::ModuleLoader& moduleLoader);
    ~MultiPassRenderer();

    void loadPreset(const core::Preset& preset);
    void cleanup();

    uint32_t render(uint32_t inputTexture, uint32_t width, uint32_t height, uint32_t outputFbo = 0,
                    const std::map<std::string, uint32_t>& externalTextures = {});

    void setMousePosition(float x, float y) { mouseX_ = x; mouseY_ = y; }
    void setMouseButtons(bool left, bool right) { mouseLeftButton_ = left; mouseRightButton_ = right; }
    void setScroll(float x, float y) { scrollX_ = x; scrollY_ = y; }
    void setScrollPosition(float xPos, float xNeg, float yPos, float yNeg) {
        scrollXPos_ = xPos; scrollXNeg_ = xNeg; scrollYPos_ = yPos; scrollYNeg_ = yNeg;
    }

    void reload();

    bool needsContinuousRendering() const;

    uint32_t getPassthroughProgram() const { return passthroughProgram_; }

private:
    void compileIfNeeded();
    void compilePass(const std::string& moduleName);
    void cleanupPasses();
    void cleanupFramebuffers();
    void setAutomaticUniforms(uint32_t program, uint32_t inputTexture, uint32_t width, uint32_t height,
                             const std::chrono::steady_clock::time_point& currentFrameTime);

    backend::Backend& backend_;
    core::ModuleLoader& moduleLoader_;

    std::vector<RenderPass> passes_;
    std::vector<uint32_t> framebuffers_;
    uint32_t framebufferWidth_;
    uint32_t framebufferHeight_;

    uint32_t vertexShader_;
    std::string vertexShaderSource_;
    uint32_t passthroughProgram_;

    const core::Preset* currentPreset_;
    bool needsCompilation_;

    std::chrono::steady_clock::time_point startTime_;
    std::chrono::steady_clock::time_point lastFrameTime_;
    uint32_t frameCount_;
    float mouseX_;
    float mouseY_;
    bool mouseLeftButton_;
    bool mouseRightButton_;
    float scrollX_;
    float scrollY_;
    float scrollXPos_;
    float scrollXNeg_;
    float scrollYPos_;
    float scrollYNeg_;
    std::mt19937 randomEngine_;
    std::uniform_real_distribution<float> randomDist_;

    std::map<std::string, uint32_t> loadedTextures_;
};

} // namespace kaisei::renderer
