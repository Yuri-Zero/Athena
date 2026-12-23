#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace v2 {
// Insert a native text element into the fullscreen frontend window that also
// holds the original version label. "text" is inserted byte-for-byte and must
// already use the UI file encoding (GBK for the 3.04 CN build). Returns an
// empty string when the window cannot be found or the file was already patched.
inline std::string injectWatermark(std::string_view source, std::string_view text) {
    if (source.find("athena_watermark") != std::string_view::npos) return {};

    std::string maskedComments(source), maskedAll(source);
    bool inComment = false, inQuote = false;
    for (size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];
        if (inComment) {
            maskedAll[i] = ' ';
            if (c == '\r' || c == '\n') {
                maskedComments[i] = c;
                inComment = false;
            } else {
                maskedComments[i] = ' ';
            }
        } else if (inQuote) {
            maskedAll[i] = ' ';
            if (c == '"') {
                maskedComments[i] = c;
                inQuote = false;
            } else if (c == '\r' || c == '\n') {
                maskedComments[i] = c;
                inQuote = false;
            } else {
                maskedComments[i] = c;
            }
        } else if (c == '#') {
            maskedComments[i] = ' ';
            maskedAll[i] = ' ';
            inComment = true;
        } else if (c == '"') {
            maskedComments[i] = c;
            maskedAll[i] = ' ';
            inQuote = true;
        }
    }

    const std::string_view wanted = "\"country_selection_panel\"";
    size_t insertAt = std::string_view::npos;
    for (size_t search = 0;;) {
        const size_t pos = maskedComments.find(wanted, search);
        if (pos == std::string_view::npos) break;
        search = pos + wanted.size();

        const size_t eq = maskedComments.rfind('=', pos);
        if (eq == std::string_view::npos) continue;
        bool gap = true;
        for (size_t i = eq + 1; i < pos; ++i) {
            const char c = maskedComments[i];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') { gap = false; break; }
        }
        if (!gap) continue;

        size_t keyEnd = eq;
        while (keyEnd > 0) {
            const char c = maskedComments[keyEnd - 1];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
            --keyEnd;
        }
        if (keyEnd < 4) continue;
        std::string_view key = std::string_view(maskedComments).substr(keyEnd - 4, 4);
        char lowered[4] = {};
        for (size_t j = 0; j < key.size(); ++j) {
            char c = key[j];
            if (c >= 'A' && c <= 'Z') c += 32;
            lowered[j] = c;
        }
        if (std::string_view(lowered, 4) != "name") continue;

        const size_t open = maskedAll.rfind('{', pos);
        if (open == std::string_view::npos) continue;
        size_t before = open;
        while (before > 0) {
            const char c = maskedComments[before - 1];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
            --before;
        }
        if (before == 0 || maskedComments[before - 1] != '=') continue;
        --before;
        while (before > 0) {
            const char c = maskedComments[before - 1];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
            --before;
        }
        const std::string_view type = "windowtype";
        if (before < type.size()) continue;
        bool isWindow = true;
        for (size_t j = 0; j < type.size(); ++j) {
            char c = maskedComments[before - type.size() + j];
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c != type[j]) { isWindow = false; break; }
        }
        if (!isWindow) continue;

        int depth = 0;
        size_t close = std::string_view::npos;
        for (size_t i = open; i < maskedAll.size(); ++i) {
            if (maskedAll[i] == '{') {
                ++depth;
            } else if (maskedAll[i] == '}') {
                if (--depth == 0) { close = i; break; }
            }
        }
        if (close == std::string_view::npos || pos > close) continue;
        insertAt = close;
        break;
    }
    if (insertAt == std::string_view::npos) return {};

    size_t line = source.rfind('\n', insertAt);
    line = (line == std::string_view::npos) ? 0 : line + 1;
    for (size_t i = line; i < insertAt; ++i) {
        const char c = source[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return {};
    }

    const std::string nl = source.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
    std::string element;
    element.reserve(512 + text.size());
    element += "\t\t\tinstantTextBoxType = {"; element += nl;
    element += "\t\t\t\tname = \"athena_watermark\""; element += nl;
    element += "\t\t\t\tposition = { x = -267 y = -25 }"; element += nl;
    element += "\t\t\t\ttextureFile = \"\""; element += nl;
    element += "\t\t\t\tfont = \"Arial12\""; element += nl;
    element += "\t\t\t\tborderSize = {x = 0 y = 0}"; element += nl;
    element += "\t\t\t\ttext = \""; element += text; element += "\""; element += nl;
    element += "\t\t\t\tOrientation = \"LOWER_RIGHT\""; element += nl;
    element += "\t\t\t\tformat = left"; element += nl;
    element += "\t\t\t\tmaxWidth = 600"; element += nl;
    element += "\t\t\t\tmaxHeight = 50"; element += nl;
    element += "\t\t\t}"; element += nl;

    std::string result;
    result.reserve(source.size() + element.size());
    result.append(source.data(), line);
    result += element;
    result.append(source.data() + line, source.size() - line);
    return result;
}
}
