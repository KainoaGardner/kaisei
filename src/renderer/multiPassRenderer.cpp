#include "renderer/multiPassRenderer.h"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include "utils/shaderErrorFormatter.h"

#include <glad/glad.h>
#include <spdlog/spdlog.h>

namespace kaisei::renderer {

namespace {

std::string readFile(const std::string& path) {
    std::vector<std::string> searchPaths = {
        path,
    };

    const char* homeDir = std::getenv("HOME");
    if (homeDir) {
        searchPaths.push_back(std::string(homeDir) + "/.local/share/kaisei/" + path);
    }

    searchPaths.push_back("/usr/share/kaisei/" + path);

    spdlog::debug("Looking for shader file: {}", path);
    for (const auto& searchPath : searchPaths) {
        spdlog::debug("  Trying: {}", searchPath);
        std::ifstream file(searchPath);
        if (file.is_open()) {
            spdlog::debug("  Found shader file at: {}", searchPath);
            std::stringstream buffer;
            buffer << file.rdbuf();
            return buffer.str();
        }
    }

    std::string searchedPaths;
    for (size_t i = 0; i < searchPaths.size(); ++i) {
        if (i > 0) searchedPaths += ", ";
        searchedPaths += searchPaths[i];
    }
    throw std::runtime_error("Failed to open file: " + path + " (searched: " + searchedPaths + ")");
}

void applyUniform(kaisei::backend::Backend& backend, uint32_t program, const std::string& name, const std::string& type, const std::string& valueStr) {
    try {
        if (type == "float") {
            backend.setUniformFloat(program, name, std::stof(valueStr));
        } else if (type == "int") {
            backend.setUniformInt(program, name, std::stoi(valueStr));
        } else if (type == "vec2" || type == "vec3" || type == "vec4") {
            std::string clean = valueStr;
            clean.erase(std::remove(clean.begin(), clean.end(), '['), clean.end());
            clean.erase(std::remove(clean.begin(), clean.end(), ']'), clean.end());
            clean.erase(std::remove(clean.begin(), clean.end(), '('), clean.end());
            clean.erase(std::remove(clean.begin(), clean.end(), ')'), clean.end());
            clean.erase(std::remove(clean.begin(), clean.end(), '"'), clean.end());
            clean.erase(std::remove(clean.begin(), clean.end(), '\''), clean.end());
            std::replace(clean.begin(), clean.end(), ',', ' ');

            std::stringstream ss(clean);
            std::vector<float> values;
            float val;
            while (ss >> val) {
                values.push_back(val);
            }

            if (type == "vec2") {
                float x = values.size() > 0 ? values[0] : 0.0f;
                float y = values.size() > 1 ? values[1] : 0.0f;
                backend.setUniformVec2(program, name, x, y);
            } else if (type == "vec3") {
                float x = values.size() > 0 ? values[0] : 0.0f;
                float y = values.size() > 1 ? values[1] : 0.0f;
                float z = values.size() > 2 ? values[2] : 0.0f;
                backend.setUniformVec3(program, name, x, y, z);
            } else if (type == "vec4") {
                float x = values.size() > 0 ? values[0] : 0.0f;
                float y = values.size() > 1 ? values[1] : 0.0f;
                float z = values.size() > 2 ? values[2] : 0.0f;
                float w = values.size() > 3 ? values[3] : 0.0f;
                backend.setUniformVec4(program, name, x, y, z, w);
            }
        } else {
            try {
                backend.setUniformFloat(program, name, std::stof(valueStr));
            } catch (...) {
                backend.setUniformInt(program, name, std::stoi(valueStr));
            }
        }
    } catch (...) {
        spdlog::warn("Failed to parse uniform '{}' of type '{}' with value '{}'", name, type, valueStr);
    }
}

} 

MultiPassRenderer::MultiPassRenderer(backend::Backend& backend, core::ModuleLoader& moduleLoader)
    : backend_(backend),
      moduleLoader_(moduleLoader),
      vertexShader_(0),
      passthroughProgram_(0),
      currentPreset_(nullptr),
      needsCompilation_(true),
      framebufferWidth_(0),
      framebufferHeight_(0),
      startTime_(std::chrono::steady_clock::now()),
      lastFrameTime_(std::chrono::steady_clock::now()),
      frameCount_(0),
      mouseX_(0.0f),
      mouseY_(0.0f),
      mouseLeftButton_(false),
      mouseRightButton_(false),
      scrollX_(0.0f),
      scrollY_(0.0f),
      scrollXPos_(0.0f),
      scrollXNeg_(0.0f),
      scrollYPos_(0.0f),
      scrollYNeg_(0.0f),
      randomEngine_(std::random_device{}()),
      randomDist_(0.0f, 1.0f)
    {

    vertexShaderSource_ = readFile("shaders/vertex.vert");

    spdlog::debug("MultiPassRenderer initialized (shaders will compile on first render)");
}

MultiPassRenderer::~MultiPassRenderer() {
    cleanup();
}

void MultiPassRenderer::loadPreset(const core::Preset& preset) {
    cleanup();
    currentPreset_ = &preset;

    spdlog::info("Preset '{}' queued for compilation (will compile on next render)", preset.name());
}

void MultiPassRenderer::compileIfNeeded() {
    if (!needsCompilation_) {
        return;
    }

    spdlog::info("Compiling shaders on render thread...");

    if (!vertexShader_) {
        try {
            vertexShader_ = backend_.compileShader(vertexShaderSource_, backend::Backend::VERTEX_SHADER);
        } catch (const std::runtime_error& e) {
            std::string errStr = e.what();
            if (errStr.find("Shader compilation failed:") == 0) {
                std::string logMsg = errStr.substr(26);
                std::string formatted = utils::formatShaderError(logMsg, vertexShaderSource_, "vertex shader", "shaders/vertex.vert");
                throw std::runtime_error(formatted);
            }
            throw;
        }
    }

    if (!passthroughProgram_) {
        std::string passthroughSource = readFile("shaders/passthrough.frag");
        try {
            uint32_t passthroughFrag = backend_.compileShader(passthroughSource, backend::Backend::FRAGMENT_SHADER);
            passthroughProgram_ = backend_.linkProgram(vertexShader_, passthroughFrag);
            glDeleteShader(passthroughFrag);
        } catch (const std::runtime_error& e) {
            std::string errStr = e.what();
            if (errStr.find("Shader compilation failed:") == 0) {
                std::string logMsg = errStr.substr(26);
                std::string formatted = utils::formatShaderError(logMsg, passthroughSource, "passthrough shader", "shaders/passthrough.frag");
                throw std::runtime_error(formatted);
            }
            throw;
        }
    }

    if (currentPreset_) {
        for (const auto& module : currentPreset_->modules()) {
            compilePass(module.moduleName);
        }
        spdlog::info("Compiled preset '{}' with {} passes", currentPreset_->name(), passes_.size());
    }

    needsCompilation_ = false;
}

void MultiPassRenderer::compilePass(const std::string& moduleName) {
    const auto* module = moduleLoader_.getModule(moduleName);
    if (!module) {
        spdlog::error("Module '{}' not found", moduleName);
        throw std::runtime_error("Module not found: " + moduleName);
    }

    if (module->isMultiPass()) {
        for (const auto& pass : module->passes()) {
            try {
                uint32_t fragShader = backend_.compileShader(
                    pass.shaderSource,
                    backend::Backend::FRAGMENT_SHADER
                );

                uint32_t program = backend_.linkProgram(vertexShader_, fragShader);

                glDeleteShader(fragShader);

                passes_.push_back({program, moduleName});

                spdlog::debug("Compiled pass '{}' for multi-pass module '{}'", pass.name, moduleName);
            } catch (const std::runtime_error& e) {
                std::string errStr = e.what();
                if (errStr.find("Shader compilation failed:") == 0) {
                    std::string logMsg = errStr.substr(26);
                    std::filesystem::path fullPath = module->path().parent_path() / pass.file;
                    std::string formatted = utils::formatShaderError(logMsg, pass.shaderSource, moduleName, fullPath.string());
                    throw std::runtime_error(formatted);
                }
                throw;
            }
        }
    } else {
        try {
            uint32_t fragShader = backend_.compileShader(
                module->shaderSource(),
                backend::Backend::FRAGMENT_SHADER
            );

            uint32_t program = backend_.linkProgram(vertexShader_, fragShader);

            glDeleteShader(fragShader);

            passes_.push_back({program, moduleName});

            spdlog::debug("Compiled pass for module '{}'", moduleName);
        } catch (const std::runtime_error& e) {
            std::string errStr = e.what();
            if (errStr.find("Shader compilation failed:") == 0) {
                std::string logMsg = errStr.substr(26);
                std::filesystem::path fullPath = module->path().parent_path() / module->metadata().shaderFile;
                std::string formatted = utils::formatShaderError(logMsg, module->shaderSource(), moduleName, fullPath.string());
                throw std::runtime_error(formatted);
            }
            throw;
        }
    }
}

uint32_t MultiPassRenderer::render(uint32_t inputTexture, uint32_t width, uint32_t height, uint32_t outputFbo,
                                   const std::map<std::string, uint32_t>& externalTextures) {
    if (width == 0 || height == 0) {
        return inputTexture;
    }

    GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);

    compileIfNeeded();

    auto now = std::chrono::steady_clock::now();

    if (passes_.empty()) {
        backend_.bindFramebuffer(outputFbo);
        backend_.setViewport(0, 0, width, height);
        backend_.clear(0.0f, 0.0f, 0.0f, 1.0f);

        backend_.useProgram(passthroughProgram_);
        setAutomaticUniforms(passthroughProgram_, inputTexture, width, height, now);

        backend_.bindTexture(inputTexture, 0);
        backend_.setUniformInt(passthroughProgram_, "u_inputTexture", 0);
        backend_.drawFullscreenQuad();

        frameCount_++;
        lastFrameTime_ = now;

        if (blendEnabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        if (depthEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        if (scissorEnabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);

        return inputTexture;
    }

    if (framebufferWidth_ != width || framebufferHeight_ != height) {
        if (!framebuffers_.empty()) {
            spdlog::info("Screen size changed from {}x{} to {}x{}, recreating framebuffers",
                        framebufferWidth_, framebufferHeight_, width, height);
            cleanupFramebuffers();
        }
        framebufferWidth_ = width;
        framebufferHeight_ = height;
    }

    while (framebuffers_.size() < 2) {
        framebuffers_.push_back(backend_.createFramebuffer(width, height));
    }

    bool needsIntermediateCopy = (outputFbo != 0);

    uint32_t currentInput = inputTexture;
    uint32_t currentFBO = 0;

    for (size_t i = 0; i < passes_.size(); ++i) {
        const auto& pass = passes_[i];

        if (i == passes_.size() - 1 && outputFbo != 0 && !needsIntermediateCopy) {
            currentFBO = outputFbo;
        } else {
            currentFBO = framebuffers_[i % 2];
        }

        backend_.bindFramebuffer(currentFBO);
        backend_.setViewport(0, 0, width, height);
        backend_.clear(0.0f, 0.0f, 0.0f, 1.0f);

        backend_.useProgram(pass.program);
        setAutomaticUniforms(pass.program, currentInput, width, height, now);

        backend_.bindTexture(currentInput, 0);
        backend_.setUniformInt(pass.program, "u_inputTexture", 0);

        const auto* module = moduleLoader_.getModule(pass.moduleName);
        if (module) {
            for (const auto& uniform : module->metadata().uniforms) {
                if (uniform.defaultValue) {
                    applyUniform(backend_, pass.program, uniform.name, uniform.type, *uniform.defaultValue);
                }
            }

            if (currentPreset_) {
                for (const auto& presetModule : currentPreset_->modules()) {
                    if (presetModule.moduleName == pass.moduleName) {
                        for (const auto& [name, value] : presetModule.uniformOverrides) {
                            std::string type = "float";
                            for (const auto& decl : module->metadata().uniforms) {
                                if (decl.name == name) {
                                    type = decl.type;
                                    break;
                                }
                            }
                            applyUniform(backend_, pass.program, name, type, value);
                        }
                        break;
                    }
                }
            }

            uint32_t textureSlot = 1;
            for (const auto& textureDecl : module->metadata().textures) {
                auto extIt = externalTextures.find(textureDecl.name);
                if (extIt != externalTextures.end()) {
                    uint32_t textureId = extIt->second;
                    if (textureId != 0) {
                        backend_.bindTexture(textureId, textureSlot);
                        backend_.setUniformInt(pass.program, textureDecl.name, textureSlot);
                        textureSlot++;
                    }
                    continue;
                }

                std::string texturePath;
                bool found = false;

                if (currentPreset_) {
                    for (const auto& presetModule : currentPreset_->modules()) {
                        if (presetModule.moduleName == pass.moduleName) {
                            auto it = presetModule.uniformOverrides.find(textureDecl.name);
                            if (it != presetModule.uniformOverrides.end()) {
                                texturePath = it->second;
                                found = true;
                            }
                            break;
                        }
                    }
                }

                if (!found && textureDecl.defaultValue) {
                    texturePath = *textureDecl.defaultValue;
                    found = true;
                }

                if (found && !texturePath.empty()) {
                    std::filesystem::path resolvedPath = texturePath;
                    if (!resolvedPath.is_absolute()) {
                        auto moduleRelative = module->path() / texturePath;
                        if (std::filesystem::exists(moduleRelative)) {
                            resolvedPath = moduleRelative;
                        }
                    }

                    std::string resolvedPathStr = resolvedPath.lexically_normal().string();
                    uint32_t textureId = 0;
                    auto cachedIt = loadedTextures_.find(resolvedPathStr);
                    if (cachedIt != loadedTextures_.end()) {
                        textureId = cachedIt->second;
                    } else {
                        try {
                            textureId = backend_.loadTextureFromFile(resolvedPathStr);
                            loadedTextures_[resolvedPathStr] = textureId;
                            spdlog::info("Loaded texture uniform '{}' for module '{}' from '{}'",
                                         textureDecl.name, pass.moduleName, resolvedPathStr);
                        } catch (const std::exception& e) {
                            spdlog::error("Failed to load texture for uniform '{}' from '{}': {}",
                                          textureDecl.name, resolvedPathStr, e.what());
                        }
                    }

                    if (textureId != 0) {
                        backend_.bindTexture(textureId, textureSlot);
                        backend_.setUniformInt(pass.program, textureDecl.name, textureSlot);
                        textureSlot++;
                    }
                }
            }
        }

        backend_.drawFullscreenQuad();

        if (i < passes_.size() - 1) {
            currentInput = backend_.getFramebufferTexture(currentFBO);
        }
    }

    if (needsIntermediateCopy) {
        uint32_t finalTexture = backend_.getFramebufferTexture(currentFBO);

        backend_.bindFramebuffer(outputFbo);
        backend_.setViewport(0, 0, width, height);
        backend_.clear(0.0f, 0.0f, 0.0f, 1.0f);

        backend_.useProgram(passthroughProgram_);
        setAutomaticUniforms(passthroughProgram_, finalTexture, width, height, now);

        backend_.bindTexture(finalTexture, 0);
        backend_.setUniformInt(passthroughProgram_, "u_inputTexture", 0);
        backend_.drawFullscreenQuad();
    }

    frameCount_++;
    lastFrameTime_ = now;

    if (blendEnabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (depthEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (scissorEnabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);

    if (outputFbo == 0) {
        if (passes_.size() == 1) {
            return backend_.getFramebufferTexture(framebuffers_[0]);
        } else {
            return backend_.getFramebufferTexture(framebuffers_[(passes_.size() - 1) % 2]);
        }
    } else {
        return 0;
    }
}

void MultiPassRenderer::cleanup() {
    cleanupPasses();
    cleanupFramebuffers();

    for (auto& [path, textureId] : loadedTextures_) {
        backend_.deleteTexture(textureId);
    }
    loadedTextures_.clear();

    if (vertexShader_) {
        glDeleteShader(vertexShader_);
        vertexShader_ = 0;
    }
    if (passthroughProgram_) {
        backend_.deleteProgram(passthroughProgram_);
        passthroughProgram_ = 0;
    }

    needsCompilation_ = true;

    spdlog::debug("Cleaned up GPU resources");
}

void MultiPassRenderer::reload() {
    if (!currentPreset_) {
        return;
    }

    spdlog::info("Reloading preset '{}'", currentPreset_->name());
    loadPreset(*currentPreset_);
}

void MultiPassRenderer::cleanupPasses() {
    for (auto& pass : passes_) {
        backend_.deleteProgram(pass.program);
    }
    passes_.clear();
}

void MultiPassRenderer::cleanupFramebuffers() {
    for (auto fbo : framebuffers_) {
        backend_.deleteFramebuffer(fbo);
    }
    framebuffers_.clear();
}

void MultiPassRenderer::setAutomaticUniforms(uint32_t program, uint32_t inputTexture, uint32_t width, uint32_t height,
                                             const std::chrono::steady_clock::time_point& currentFrameTime) {
    float elapsed = std::chrono::duration<float>(currentFrameTime - startTime_).count();
    float deltaTime = std::chrono::duration<float>(currentFrameTime - lastFrameTime_).count();

    backend_.setUniformFloat(program, "u_time", elapsed);
    backend_.setUniformFloat(program, "u_deltaTime", deltaTime);
    backend_.setUniformVec2(program, "u_resolution", static_cast<float>(width), static_cast<float>(height));
    backend_.setUniformVec2(program, "u_texelSize", 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height));
    backend_.setUniformInt(program, "u_frame", frameCount_);
    backend_.setUniformFloat(program, "u_random", randomDist_(randomEngine_));

    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    std::tm* local_time = std::localtime(&time_t_now);
    float year = static_cast<float>(local_time->tm_year + 1900);
    float month = static_cast<float>(local_time->tm_mon + 1);
    float day = static_cast<float>(local_time->tm_mday);
    float seconds = static_cast<float>(local_time->tm_hour * 3600 + local_time->tm_min * 60 + local_time->tm_sec);
    backend_.setUniformVec4(program, "u_date", year, month, day, seconds);

    uint32_t inputWidth, inputHeight;
    backend_.getTextureSize(inputTexture, inputWidth, inputHeight);
    backend_.setUniformVec2(program, "u_inputSize", static_cast<float>(inputWidth), static_cast<float>(inputHeight));

    backend_.setUniformVec2(program, "u_mouse", mouseX_, mouseY_);
    backend_.setUniformVec2(program, "u_scroll", scrollX_, scrollY_);
    backend_.setUniformVec4(program, "u_scrollPosition", scrollXPos_, scrollXNeg_, scrollYPos_, scrollYNeg_);
    backend_.setUniformVec4(program, "u_mouseButtons",
        mouseLeftButton_ ? 1.0f : 0.0f,
        mouseRightButton_ ? 1.0f : 0.0f,
        0.0f, 0.0f);
}

bool MultiPassRenderer::needsContinuousRendering() const {
    return currentPreset_ && currentPreset_->animated();
}

} // namespace kaisei::renderer
