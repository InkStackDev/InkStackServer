#pragma once

#include "../BlogAdminServlet.hpp"

#include "../../SessionData.hpp"

class MediaUpdateServlet : public BlogAdminServlet {
public:
    MediaUpdateServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};
