/**
 * @file SubscriptionPage.hpp
 * @brief 订阅确认/退订结果页渲染
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <Chen/Config/Config.hpp>
#include <Chen/Http/Http.hpp>

#include <string>

#include "../../Config/AppConfig.hpp"
#include "../../Config/AuthConfig.hpp"

inline std::string NormalizePublicBaseUrlCandidate(std::string value)
{
    const size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const size_t last = value.find_last_not_of(" \t\r\n");
    value = value.substr(first, last - first + 1);
    while (!value.empty() && value.back() == '/') {
        value.pop_back();
    }
    return value;
}

inline bool IsAbsoluteHttpBaseUrl(const std::string& value)
{
    size_t host_offset = 0;
    if (value.rfind("https://", 0) == 0) {
        host_offset = 8;
    } else if (value.rfind("http://", 0) == 0) {
        host_offset = 7;
    } else {
        return false;
    }
    if (host_offset >= value.size() || value[host_offset] == '/' || value[host_offset] == '~') {
        return false;
    }
    for (char c : value) {
        const unsigned char ch = static_cast<unsigned char>(c);
        if (ch <= 0x20 || ch == 0x7f || c == '"' || c == '\'') {
            return false;
        }
    }
    return true;
}

inline std::string ResolvePublicBaseUrl(chen::http::HttpRequest::ptr request)
{
    std::string base = NormalizePublicBaseUrlCandidate(GetPublicBaseUrl());
    if (!IsAbsoluteHttpBaseUrl(base)) {
        base = NormalizePublicBaseUrlCandidate(GetGithubOAuth().frontend_base);
    }
    if (!IsAbsoluteHttpBaseUrl(base)) {
        std::string host = request ? request->getHeader("X-Forwarded-Host") : "";
        if (host.empty() && request) {
            host = request->getHeader("Host");
        }
        if (host.empty()) {
            host = "localhost";
        }
        std::string proto = request ? request->getHeader("X-Forwarded-Proto") : "";
        const size_t comma = proto.find(',');
        if (comma != std::string::npos) {
            proto = proto.substr(0, comma);
        }
        const size_t first = proto.find_first_not_of(" \t");
        const size_t last = proto.find_last_not_of(" \t");
        proto = first == std::string::npos ? "" : proto.substr(first, last - first + 1);
        if (proto != "https") {
            proto = "http";
        }
        base = proto + "://" + host;
    }
    while (!base.empty() && base.back() == '/') {
        base.pop_back();
    }
    return base;
}

inline std::string RenderSubscriptionPage(const std::string& title, const std::string& message)
{
    return "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" "
           "content=\"width=device-width,initial-scale=1\"><title>"
        + title
        + "</title></head><body style=\"margin:0;display:flex;min-height:100vh;align-items:center;"
          "justify-content:center;background:#f7f8fa;font-family:-apple-system,BlinkMacSystemFont,"
          "'Segoe UI',Roboto,sans-serif;color:#1a1a1a\"><div style=\"max-width:420px;padding:40px 32px;"
          "background:#fff;border-radius:16px;box-shadow:0 8px 32px rgba(0,0,0,.08);text-align:center\">"
          "<h1 style=\"font-size:20px;margin:0 0 16px\">"
        + title + "</h1><p style=\"font-size:15px;line-height:1.7;color:#555;margin:0\">" + message
        + "</p></div></body></html>";
}
