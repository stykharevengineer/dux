// dux — desktop app entry point.
// A stykharev production.

#include <GLFW/glfw3.h>

#include <cstdio>
#include <memory>
#include <string>

#include "app.hpp"
#include "assets.hpp"
#include "fonts.hpp"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "platform.hpp"

namespace {

dux::gui::App* g_app = nullptr;

void on_glfw_error(int code, const char* desc) { std::fprintf(stderr, "GLFW error %d: %s\n", code, desc); }

void on_drop(GLFWwindow*, int count, const char** paths) {
    if (g_app && count > 0) g_app->on_drop(paths[0]);
}

void set_window_icon(GLFWwindow* window) {
#if !defined(__APPLE__)
    using namespace dux_assets;
    GLFWimage images[3] = {
        {32, 32, const_cast<unsigned char*>(icon_32)},
        {64, 64, const_cast<unsigned char*>(icon_64)},
        {128, 128, const_cast<unsigned char*>(icon_128)},
    };
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) glfwSetWindowIcon(window, 3, images);
#else
    (void)window;
#endif
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args = dux::gui::utf8_args(argc, argv);

    glfwSetErrorCallback(on_glfw_error);
    if (!glfwInit()) return 1;

#if defined(__APPLE__)
    const char* glsl_version = "#version 150";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GL_TRUE);
#else
    const char* glsl_version = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#endif
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GL_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 0);

    GLFWwindow* window = glfwCreateWindow(1320, 840, "dux", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwSetWindowSizeLimits(window, 960, 620, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    set_window_icon(window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // layout is fixed; preferences live in settings.ini
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);
    dux::gui::load_fonts();

    float scale = ImGui_ImplGlfw_GetContentScaleForWindow(window);
    auto app = std::make_unique<dux::gui::App>(window, scale);
    g_app = app.get();
    glfwSetDropCallback(window, on_drop);

    if (args.size() > 1) app->start_scan(args[1]);

    int idle_frames = 0;
    while (!glfwWindowShouldClose(window)) {
        // Redraw continuously only while something animates; otherwise sleep until input arrives.
        if (app->animating() || idle_frames < 3)
            glfwPollEvents();
        else
            glfwWaitEventsTimeout(0.5);

        float s = ImGui_ImplGlfw_GetContentScaleForWindow(window);
        app->set_dpi_scale(s);

        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(0.2);
            continue;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        app->frame();
        ImGui::Render();

        int w = 0, h = 0;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);

        bool input = io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || ImGui::IsAnyItemActive() ||
                     io.InputQueueCharacters.Size > 0;
        idle_frames = input ? 0 : idle_frames + 1;
    }

    g_app = nullptr;
    app.reset();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
