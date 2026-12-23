#include "v2.h"
#include "watermark.h"

namespace v2 {
std::string athenaWatermarkUI(string_view source) {
    static constexpr wchar_t text[] = L"Athena is active. Developed by Yuri 0 (鸽王尤里零).";
    constexpr int chars = static_cast<int>(sizeof(text) / sizeof(text[0]) - 1);
    const int bytes = WideCharToMultiByte(936, 0, text, chars, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) return {};
    std::string gbk(static_cast<size_t>(bytes), '\0');
    if (!WideCharToMultiByte(936, 0, text, chars, gbk.data(), bytes, nullptr, nullptr)) return {};
    return injectWatermark(source, gbk);
}
}
