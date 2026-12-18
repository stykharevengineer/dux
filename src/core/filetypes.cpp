#include "filetypes.hpp"

#include <unordered_map>

namespace dux {

namespace {

const std::unordered_map<std::string, Category>& table() {
    static const std::unordered_map<std::string, Category> t = [] {
        std::unordered_map<std::string, Category> m;
        auto add = [&m](Category c, std::initializer_list<const char*> exts) {
            for (const char* e : exts) m.emplace(e, c);
        };
        add(Category::Image, {"jpg", "jpeg", "png", "gif", "bmp", "tif", "tiff", "webp", "heic", "heif", "raw",
                              "cr2", "cr3", "nef", "arw", "dng", "psd", "svg", "ico", "icns", "avif", "xcf", "kra"});
        add(Category::Video, {"mp4", "mkv", "mov", "avi", "wmv", "flv", "webm", "m4v", "mpg", "mpeg", "3gp", "ts",
                              "mts", "m2ts", "vob", "prproj", "braw"});
        add(Category::Audio, {"mp3", "flac", "wav", "aac", "ogg", "oga", "opus", "m4a", "wma", "aiff", "aif", "alac",
                              "mid", "midi", "ape"});
        add(Category::Archive, {"zip", "rar", "7z", "tar", "gz", "tgz", "bz2", "xz", "zst", "lz4", "lzma", "cab",
                                "iso", "img", "dmg", "vmdk", "vdi", "vhd", "vhdx", "qcow2", "ova", "wim", "pak"});
        add(Category::Document, {"pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "odt", "ods", "odp", "rtf",
                                 "txt", "md", "epub", "mobi", "djvu", "csv", "pages", "numbers", "key", "tex"});
        add(Category::Code, {"c", "cc", "cpp", "cxx", "h", "hh", "hpp", "hxx", "py", "js", "mjs", "ts", "tsx",
                             "jsx", "java", "kt", "go", "rs", "rb", "php", "cs", "swift", "m", "mm", "lua", "sh",
                             "ps1", "html", "css", "scss", "json", "yaml", "yml", "toml", "xml", "sql", "ipynb",
                             "cmake", "gradle", "vue", "dart", "zig", "pyc", "o", "obj", "pdb", "class", "jar",
                             "whl", "map"});
        add(Category::Binary, {"exe", "dll", "so", "dylib", "a", "lib", "msi", "deb", "rpm", "apk", "aab", "appimage",
                               "pkg", "bin", "sys", "efi", "node", "wasm", "snap", "flatpak", "ipa", "xapk"});
        // "ts" is ambiguous (TypeScript vs MPEG-TS); TypeScript is far more common on dev machines.
        m["ts"] = Category::Code;
        return m;
    }();
    return t;
}

}  // namespace

Category category_of(const std::string& ext) {
    auto it = table().find(ext);
    return it == table().end() ? Category::Other : it->second;
}

}  // namespace dux
