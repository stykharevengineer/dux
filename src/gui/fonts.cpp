#include "fonts.hpp"

#include <cstdio>
#include <string>
#include <vector>

#include "assets.hpp"
#include "theme.hpp"

namespace dux::gui {

namespace {

ImFont* g_sans = nullptr;
ImFont* g_sans_bold = nullptr;
ImFont* g_display = nullptr;
ImFont* g_mono = nullptr;
ImFont* g_mono_bold = nullptr;

// System fonts merged in as fallbacks so CJK, Arabic, Hebrew... file names render.
struct Fallback {
    std::vector<unsigned char> data;
};
std::vector<Fallback> g_fallbacks;

bool read_file(const char* path, std::vector<unsigned char>& out) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n <= 0) {
        std::fclose(f);
        return false;
    }
    out.resize(static_cast<std::size_t>(n));
    bool ok = std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

void load_fallbacks() {
    // First match of each group is used.
    const std::vector<std::vector<const char*>> groups = {
#ifdef _WIN32
        {"C:\\Windows\\Fonts\\segoeui.ttf"},
        {"C:\\Windows\\Fonts\\msyh.ttc", "C:\\Windows\\Fonts\\msyh.ttf", "C:\\Windows\\Fonts\\simsun.ttc"},
        {"C:\\Windows\\Fonts\\malgun.ttf"},
#elif defined(__APPLE__)
        {"/System/Library/Fonts/Supplemental/Arial Unicode.ttf", "/Library/Fonts/Arial Unicode.ttf"},
        {"/System/Library/Fonts/Hiragino Sans GB.ttc", "/System/Library/Fonts/STHeiti Medium.ttc"},
        {"/System/Library/Fonts/AppleSDGothicNeo.ttc"},
#else
        {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
         "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"},
        {"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
         "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
         "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
         "/usr/share/fonts/opentype/noto-cjk/NotoSansCJK-Regular.ttc",
         "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc"},
#endif
    };
    for (const auto& group : groups) {
        for (const char* path : group) {
            Fallback fb;
            if (read_file(path, fb.data)) {
                g_fallbacks.push_back(std::move(fb));
                break;
            }
        }
    }
}

ImFont* add_embedded(const unsigned char* data, std::size_t size, const char* name) {
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    std::snprintf(cfg.Name, sizeof cfg.Name, "%s", name);
    ImFont* f = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data),
                                                           static_cast<int>(size), kFontBody, &cfg);
    for (auto& fb : g_fallbacks) {
        ImFontConfig m;
        m.MergeMode = true;
        m.FontDataOwnedByAtlas = false;
        ImGui::GetIO().Fonts->AddFontFromMemoryTTF(fb.data.data(), static_cast<int>(fb.data.size()), kFontBody, &m);
    }
    return f;
}

}  // namespace

void load_fonts() {
    namespace a = dux_assets;
    load_fallbacks();
    g_sans = add_embedded(a::font_ui_regular, a::font_ui_regular_size, "Inter");
    g_sans_bold = add_embedded(a::font_ui_bold, a::font_ui_bold_size, "Inter SemiBold");
    g_display = add_embedded(a::font_display, a::font_display_size, "Montserrat ExtraBold");
    g_mono = add_embedded(a::font_mono_regular, a::font_mono_regular_size, "Anonymous Pro");
    g_mono_bold = add_embedded(a::font_mono_bold, a::font_mono_bold_size, "Anonymous Pro Bold");
}

ImFont* font_body() { return theme().mono ? g_mono : g_sans; }
ImFont* font_bold() { return theme().mono ? g_mono_bold : g_sans_bold; }
ImFont* font_display() { return theme().mono ? g_mono_bold : g_display; }
ImFont* font_mono() { return g_mono; }

}  // namespace dux::gui
