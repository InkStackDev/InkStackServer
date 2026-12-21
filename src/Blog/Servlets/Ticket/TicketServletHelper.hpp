/**
 * @file TicketServletHelper.hpp
 * @brief 工单协作 Servlet 的 JSON 组装与错误码映射
 * @author Christins
 * @date 2026-12-21
 * @copyright Apache 2.0
 */
#pragma once

#include "../../Service/TicketCollaborationService.hpp"
#include "../../SessionData.hpp"

#include <json/json.h>

void SetTicketCollaborationError(Result::ptr result, TicketCollaborationService::Result code, const std::string& type);

Json::Value BuildTicketCommentJson(const TicketCommentView& view, const Viewer& viewer, bool can_delete_any);

Json::Value BuildTicketActivityJson(const DB::TicketActivityInfo::ptr& info);
