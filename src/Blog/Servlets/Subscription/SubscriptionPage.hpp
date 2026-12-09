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

inline std::string ResolvePublicBaseUrl(chen::http::HttpRequest::ptr request)
{
    std::string base = GetPublicBaseUrl();
    if (base.empty()) {
        base = GetGithubOAuth().frontend_base;
    }
    if (base.empty()) {
        std::string host = request ? request->getHeader("Host") : "";
        if (host.empty()) {
            host = "localhost";
        }
        std::string proto = request ? request->getHeader("X-Forwarded-Proto") : "";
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
