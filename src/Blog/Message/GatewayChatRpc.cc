#include "GatewayChatRpc.hpp"

#include "MessageRouter.hpp"

#include "../Domain/UserTypes.hpp"
#include "../../Common/ErrorCodes.hpp"
#include "../Service/ConversationService.hpp"
#include "../Service/UserQueryService.hpp"

#include <Chen/Log/Log.hpp>
#include <Chen/Util/JsonUtil.hpp>

#include "protocol_gw_chat.h" // IWYU pragma: keep

static chen::Logger::ptr logger = LOG_ROOT();

static tagChatSendRsp SendError(int32_t code, const std::string& message)
{
    tagChatSendRsp rsp{};
    rsp.Code = code;
    rsp.ErrMsg = message;
    return rsp;
}

static tagChatReadRsp ReadError(int32_t code, const std::string& message)
{
    tagChatReadRsp rsp{};
    rsp.Code = code;
    rsp.ErrMsg = message;
    return rsp;
}

static Json::Value BuildMessageJson(const DB::ConversationMessageInfo::ptr& msg, int64_t uid)
{
    Json::Value json;
    json["id"] = static_cast<Json::Int64>(msg->getId());
    json["from_me"] = (msg->getSenderId() == uid);
    json["text"] = msg->getContent();
    json["create_time"] = static_cast<Json::Int64>(msg->getCreateTime());
    return json;
}

static bool CheckChatUser(int64_t uid)
{
    if (uid <= 0) {
        return false;
    }
    int32_t role = 0;
    bool deleted = false;
    if (!UserQueryService::GetRole(uid, role, deleted) || deleted || role == UserRole::USER) {
        return false;
    }
    return true;
}

static tagChatSendRsp HandleSend(const tagChatSendReq& req)
{
    if (!CheckChatUser(req.Uid)) {
        return SendError(ACCESS_DENIED, "Chat not available for normal users");
    }
    if (req.ConversationId <= 0 || req.Text.empty()) {
        return SendError(PARAM_MISSING, "conversation_id and text required");
    }
    if (req.Text.size() > ConversationService::kMaxMessageLen) {
        return SendError(MESSAGE_TEXT_TOO_LONG, "Message too long");
    }

    DB::ConversationInfo::ptr conv;
    const auto get_rt = ConversationService::GetForUser(req.ConversationId, req.Uid, conv);
    if (get_rt == ConversationService::GetResult::NotFound) {
        return SendError(MESSAGE_CONVERSATION_NOT_FOUND, "Conversation not found");
    }
    if (get_rt == ConversationService::GetResult::AccessDenied) {
        return SendError(ACCESS_DENIED, "Access denied");
    }
    if (get_rt != ConversationService::GetResult::Ok) {
        return SendError(DB_OPERATION_FAILED, "Database error");
    }

    auto msg = ConversationService::SendMessage(req.ConversationId, req.Uid, req.Text);
    if (!msg) {
        return SendError(MESSAGE_SEND_FAILED, "Send failed");
    }

    const int64_t peer_id = conv->getUserAId() == req.Uid ? conv->getUserBId() : conv->getUserAId();
    auto router = MessageRouter::Get();
    const bool recipient_online = router && router->IsUserOnline(peer_id);

    tagChatSendRsp rsp{};
    rsp.ConversationId = req.ConversationId;
    rsp.ClientId = req.ClientId;
    rsp.PeerId = peer_id;
    rsp.RecipientOnline = recipient_online;
    rsp.MessageId = static_cast<int64_t>(msg->getId());
    rsp.MessageText = msg->getContent();
    rsp.MessageCreateTime = msg->getCreateTime();

    if (recipient_online) {
        Json::Value push;
        push["type"] = "message";
        push["conversation_id"] = static_cast<Json::Int64>(req.ConversationId);
        Json::Value push_msg = BuildMessageJson(msg, peer_id);
        push_msg["from_me"] = false;
        push["message"] = push_msg;
        SendChatToUser(peer_id, chen::JsonUtil::ToString(push));
    }

    INFO(logger) << "[GatewayChatRpc] send uid=" << req.Uid << " conv=" << req.ConversationId
                 << " msg_id=" << rsp.MessageId << " peer=" << peer_id;
    return rsp;
}

static tagChatReadRsp HandleRead(const tagChatReadReq& req)
{
    if (!CheckChatUser(req.Uid)) {
        return ReadError(ACCESS_DENIED, "Chat not available for normal users");
    }
    if (req.ConversationId <= 0) {
        return ReadError(PARAM_MISSING, "conversation_id required");
    }

    DB::ConversationInfo::ptr conv;
    const auto get_rt = ConversationService::GetForUser(req.ConversationId, req.Uid, conv);
    if (get_rt == ConversationService::GetResult::NotFound) {
        return ReadError(MESSAGE_CONVERSATION_NOT_FOUND, "Conversation not found");
    }
    if (get_rt == ConversationService::GetResult::AccessDenied) {
        return ReadError(ACCESS_DENIED, "Access denied");
    }
    if (get_rt != ConversationService::GetResult::Ok) {
        return ReadError(DB_OPERATION_FAILED, "Database error");
    }

    if (!ConversationService::MarkRead(req.ConversationId, req.Uid)) {
        return ReadError(DB_OPERATION_FAILED, "Mark read failed");
    }

    const int64_t peer_id = conv->getUserAId() == req.Uid ? conv->getUserBId() : conv->getUserAId();
    auto router = MessageRouter::Get();
    const bool recipient_online = router && router->IsUserOnline(peer_id);

    tagChatReadRsp rsp{};
    rsp.ConversationId = req.ConversationId;
    rsp.PeerId = peer_id;
    rsp.RecipientOnline = recipient_online;

    if (recipient_online) {
        Json::Value push;
        push["type"] = "read";
        push["conversation_id"] = static_cast<Json::Int64>(req.ConversationId);
        push["unread"] = 0;
        SendChatToUser(peer_id, chen::JsonUtil::ToString(push));
    }

    return rsp;
}

bool GatewayChatRpcInit(const chen::rpc::RpcClient::ptr& client)
{
    if (!client || !client->isConnected()) {
        return false;
    }

    client->registerMethod(GW_CMD_CHAT_SEND, HandleSend);
    client->registerMethod(GW_CMD_CHAT_READ, HandleRead);
    INFO(logger) << "GatewayChatRpc registered: send=" << GW_CMD_CHAT_SEND << " read=" << GW_CMD_CHAT_READ;
    return true;
}
