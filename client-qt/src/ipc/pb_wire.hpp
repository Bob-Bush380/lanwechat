#pragma once

#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace lanwechat::ipc {

inline constexpr uint32_t kProtocolVersion = 2;
inline constexpr uint32_t kMaxFrameBytes = 16u * 1024u * 1024u;

// --- Protobuf wire primitives (proto3 compatible with Rust prost) ---

class PbWriter {
public:
    void writeVarint(uint64_t v) {
        while (v >= 0x80) {
            buf_.push_back(static_cast<uint8_t>((v & 0x7Fu) | 0x80u));
            v >>= 7;
        }
        buf_.push_back(static_cast<uint8_t>(v));
    }

    void writeTag(uint32_t fieldNum, uint8_t wireType) {
        writeVarint((static_cast<uint64_t>(fieldNum) << 3) | wireType);
    }

    void writeUInt64(uint32_t fieldNum, uint64_t v, bool force = false) {
        if (v == 0 && !force) return;
        writeTag(fieldNum, 0);
        writeVarint(v);
    }

    void writeInt64(uint32_t fieldNum, int64_t v, bool force = false) {
        writeUInt64(fieldNum, static_cast<uint64_t>(v), force);
    }

    void writeUInt32(uint32_t fieldNum, uint32_t v, bool force = false) {
        writeUInt64(fieldNum, v, force);
    }

    void writeBool(uint32_t fieldNum, bool v, bool force = false) {
        if (!v && !force) return;
        writeTag(fieldNum, 0);
        buf_.push_back(v ? 1 : 0);
    }

    void writeString(uint32_t fieldNum, const std::string& s, bool force = false) {
        if (s.empty() && !force) return;
        writeTag(fieldNum, 2);
        writeVarint(s.size());
        buf_.insert(buf_.end(), s.begin(), s.end());
    }

    void writeBytes(uint32_t fieldNum, const std::vector<uint8_t>& b, bool force = false) {
        if (b.empty() && !force) return;
        writeTag(fieldNum, 2);
        writeVarint(b.size());
        buf_.insert(buf_.end(), b.begin(), b.end());
    }

    void writeSubmessage(uint32_t fieldNum, const std::vector<uint8_t>& sub, bool force = true) {
        if (sub.empty() && !force) return;
        writeTag(fieldNum, 2);
        writeVarint(sub.size());
        buf_.insert(buf_.end(), sub.begin(), sub.end());
    }

    const std::vector<uint8_t>& data() const { return buf_; }
    std::vector<uint8_t> take() { return std::move(buf_); }

private:
    std::vector<uint8_t> buf_;
};

class PbReader {
public:
    PbReader(const uint8_t* data, size_t len) : data_(data), len_(len) {}

    bool atEnd() const { return pos_ >= len_; }

    bool readVarint(uint64_t& out) {
        out = 0;
        int shift = 0;
        while (pos_ < len_ && shift < 64) {
            uint8_t b = data_[pos_++];
            out |= static_cast<uint64_t>(b & 0x7Fu) << shift;
            if ((b & 0x80u) == 0) return true;
            shift += 7;
        }
        return false;
    }

    bool readTag(uint32_t& fieldNum, uint8_t& wireType) {
        uint64_t v = 0;
        if (!readVarint(v)) return false;
        fieldNum = static_cast<uint32_t>(v >> 3);
        wireType = static_cast<uint8_t>(v & 0x07u);
        return fieldNum != 0;
    }

    bool readBytesSlice(const uint8_t*& ptr, size_t& outLen) {
        uint64_t n = 0;
        if (!readVarint(n)) return false;
        if (n > len_ - pos_) return false;
        ptr = data_ + pos_;
        outLen = static_cast<size_t>(n);
        pos_ += outLen;
        return true;
    }

    bool readString(std::string& out) {
        const uint8_t* ptr = nullptr;
        size_t n = 0;
        if (!readBytesSlice(ptr, n)) return false;
        out.assign(reinterpret_cast<const char*>(ptr), n);
        return true;
    }

    bool skipField(uint8_t wireType) {
        uint64_t tmp = 0;
        switch (wireType) {
            case 0: return readVarint(tmp);
            case 1:
                if (len_ - pos_ < 8) return false;
                pos_ += 8;
                return true;
            case 2: {
                const uint8_t* p = nullptr;
                size_t n = 0;
                return readBytesSlice(p, n);
            }
            case 5:
                if (len_ - pos_ < 4) return false;
                pos_ += 4;
                return true;
            default:
                return false;
        }
    }

private:
    const uint8_t* data_;
    size_t len_;
    size_t pos_ = 0;
};

// --- DTOs ---

struct ServerInfo {
    std::string name;
    std::string host;
    uint32_t port = 0;
    std::string fp_prefix;
    std::string fp_full;
};

struct ServerList {
    std::vector<ServerInfo> servers;
};

struct AppState {
    bool account_exists = false;
    bool logged_in = false;
    std::string user_id;
    std::string nickname;
    std::string server_addr;
    std::string server_fingerprint;
    std::string theme;
    bool enter_sends = true;
    std::string connection_state;
    bool password_set = false;
    std::string avatar;
};

struct Account {
    std::string user_id;
    std::string nickname;
    std::string server_addr;
    std::string server_name;
    std::string avatar;
};

struct Contact {
    std::string user_id;
    std::string nickname;
    std::string remark;
    std::string ik_sign_pub_hex;
    std::string ik_dh_pub_hex;
    bool verified = false;
    bool key_changed = false;
    bool blocked = false;
    bool online = false;
    std::string avatar;
};

struct ContactList {
    std::vector<Contact> contacts;
};

struct ContactGroup {
    std::string group_id;
    std::string name;
    std::vector<std::string> member_ids;
};

struct ContactGroupList {
    std::vector<ContactGroup> groups;
};

struct SafetyInfo {
    std::string digits;
    std::string qr_payload;
    bool verified = false;
    std::string peer_id;
};

struct Member {
    std::string user_id;
    std::string nickname;
    std::string role;
};

struct Group {
    std::string group_id;
    std::string name;
    std::string announcement;
    std::string my_alias;
    uint64_t epoch = 0;
    std::vector<Member> members;
    std::string owner_id;
    bool muted = false;
    bool pinned = false;
};

struct GroupList {
    std::vector<Group> groups;
};

struct Attachment {
    std::string attachment_id;
    std::string msg_uuid;
    std::string blob_id;
    std::string file_name;
    uint64_t file_size = 0;
    std::string mime_type;
    std::string local_path;
    std::string thumb_path;
    std::string transfer_state;
    uint64_t transferred_bytes = 0;
    uint64_t total_bytes = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    bool is_image = false;
    std::string error;
    bool is_mine = false;
};

struct AttachmentList {
    std::vector<Attachment> attachments;
};

struct Message {
    uint64_t local_id = 0;
    std::string msg_uuid;
    std::string conv_id;
    std::string sender_id;
    std::string sender_name;
    std::string msg_type;
    std::string text;
    std::string reply_to_uuid;
    std::string reply_preview;
    std::string reply_sender_name;
    std::string reply_image_path;
    std::string send_status;
    int64_t created_at_ms = 0;
    bool is_revoked = false;
    bool is_mine = false;
    std::vector<std::string> mentioned_ids;
    bool at_all = false;
    bool has_attachment = false;
    Attachment attachment;
};

struct MessageList {
    std::vector<Message> messages;
    bool has_more = false;
};

struct Conversation {
    std::string conv_id;
    std::string conv_type;
    std::string peer_id;
    std::string title;
    std::string last_msg_preview;
    int64_t last_msg_at_ms = 0;
    uint32_t unread_count = 0;
    uint32_t at_me_count = 0;
    bool pinned = false;
    bool muted = false;
    std::string draft;
    std::vector<std::string> member_ids;
};

struct ConversationList {
    std::vector<Conversation> conversations;
};

struct SendResult {
    std::string msg_uuid;
    uint64_t local_id = 0;
};

struct SearchResult {
    std::vector<Contact> contacts;
    std::vector<Conversation> groups;
    std::vector<Message> messages;
    std::string query;
};

struct Settings {
    std::string theme;
    bool enter_sends = true;
    bool close_to_tray = true;
    bool notifications = true;
    std::string server_addr;
    std::string server_fingerprint;
    std::string data_dir;
};

struct Empty {};

// --- App request (Qt -> Core), one generic carrier per oneof branch ---

struct AppRequest {
    enum class Kind {
        GetAppState = 1,
        DiscoverServers = 2,
        SetServer = 3,
        RegisterAccount = 4,
        Login = 5,
        Logout = 6,
        ListDirectory = 7,
        AddContact = 8,
        ListContacts = 9,
        UpdateContact = 10,
        SafetyNumber = 11,
        SetVerified = 12,
        ListConversations = 13,
        ListMessages = 14,
        SendText = 15,
        MarkRead = 16,
        Revoke = 17,
        DeleteMessages = 18,
        SetConversationFlags = 19,
        SaveDraft = 20,
        CreateGroup = 21,
        GroupDetail = 22,
        UpdateGroup = 23,
        GroupMemberOp = 24,
        SendAttachment = 25,
        AttachmentAction = 26,
        SaveAttachment = 27,
        ListAttachments = 28,
        Search = 29,
        GetSettings = 30,
        SetSettings = 31,
        ExportBackup = 32,
        ImportBackup = 33,
        DeleteConversation = 34,
        ListGroups = 35,
        ListContactGroups = 36,
        SaveContactGroups = 37,
        UpdateProfile = 38,
        UploadMigrationBackup = 39,
        RestoreMigrationBackupFromServer = 40,
    };

    Kind kind = Kind::GetAppState;
    // Generic slots; meaning depends on kind (documented in IpcClient wrappers).
    std::string text1;
    std::string text2;
    std::string text3;
    std::string text4;
    std::string text5;
    std::string text6;
    std::vector<std::string> items;
    std::vector<ContactGroup> groups;
    uint64_t number1 = 0;
    uint64_t number2 = 0;
    bool flag1 = false;
    bool flag2 = false;
    bool flag3 = false;
};

struct AppResponse {
    bool ok = false;
    std::string error;
    std::variant<std::monostate, AppState, ServerList, Account, ContactList, Contact,
                 SafetyInfo, ConversationList, MessageList, SendResult, Group,
                 AttachmentList, SearchResult, Settings, GroupList, ContactGroupList, Empty>
        result;
};

// --- Events ---

struct ConnectionStateEvent {
    std::string state;
    std::string detail;
};

struct IncomingMessageEvent {
    Message message;
    Conversation conversation;
};

struct ConversationChangedEvent {
    Conversation conversation;
};

struct MessageUpdatedEvent {
    Message message;
};

struct ContactChangedEvent {
    Contact contact;
};

struct GroupChangedEvent {
    Group group;
};

struct TransferProgressEvent {
    std::string attachment_id;
    std::string msg_uuid;
    uint64_t transferred = 0;
    uint64_t total = 0;
    std::string state;
    std::string error;
};

struct IdentityKeyChangedEvent {
    std::string peer_id;
    std::string display_name;
};

struct ToastEvent {
    std::string text;
    int32_t level = 0;
};

struct LoggedOutEvent {
    std::string reason;
};

struct ConversationRemovedEvent {
    std::string conv_id;
};

struct ContactGroupsChangedEvent {
    ContactGroupList groups;
};

struct CoreReadyEvent {
    std::string data_dir;
    std::string ipc_endpoint;
};

struct HeartbeatEvent {
    int64_t core_timestamp_ms = 0;
    uint64_t uptime_secs = 0;
};

struct CoreEvent {
    std::variant<std::monostate, CoreReadyEvent, HeartbeatEvent, ConnectionStateEvent,
                 IncomingMessageEvent, ConversationChangedEvent, MessageUpdatedEvent,
                 ContactChangedEvent, GroupChangedEvent, TransferProgressEvent,
                 IdentityKeyChangedEvent, ToastEvent, LoggedOutEvent, ConversationRemovedEvent,
                 ContactGroupsChangedEvent>
        kind;
};

struct AuthHandshakeRequest {
    std::string token;
    uint32_t protocol_version = kProtocolVersion;
};

struct AuthHandshakeResponse {
    bool accepted = false;
    std::string core_version;
    std::string message;
};

struct PingRequest {
    int64_t client_timestamp_ms = 0;
    std::string echo_payload;
};

struct PongResponse {
    int64_t client_timestamp_ms = 0;
    int64_t core_timestamp_ms = 0;
    std::string echo_payload;
};

struct ErrorResponse {
    uint32_t code = 0;
    std::string message;
};

struct ShutdownRequest {
    std::string reason;
};

struct ShutdownResponse {
    bool ok = false;
};

using IpcPayload =
    std::variant<std::monostate, AuthHandshakeRequest, AuthHandshakeResponse, PingRequest,
                 PongResponse, ErrorResponse, AppRequest, AppResponse, CoreEvent, ShutdownRequest,
                 ShutdownResponse>;

struct IpcPacket {
    uint64_t request_id = 0;
    IpcPayload payload;
};

// --- Encoders ---

inline std::vector<uint8_t> encodeAttachment(const Attachment& a) {
    PbWriter w;
    w.writeString(1, a.attachment_id);
    w.writeString(2, a.msg_uuid);
    w.writeString(3, a.blob_id);
    w.writeString(4, a.file_name);
    w.writeUInt64(5, a.file_size);
    w.writeString(6, a.mime_type);
    w.writeString(7, a.local_path);
    w.writeString(8, a.thumb_path);
    w.writeString(9, a.transfer_state);
    w.writeUInt64(10, a.transferred_bytes);
    w.writeUInt64(11, a.total_bytes);
    w.writeUInt32(12, a.width);
    w.writeUInt32(13, a.height);
    w.writeBool(14, a.is_image);
    w.writeString(15, a.error);
    w.writeBool(16, a.is_mine);
    return w.take();
}

inline std::vector<uint8_t> encodeContactGroup(const ContactGroup& g) {
    PbWriter w;
    w.writeString(1, g.group_id);
    w.writeString(2, g.name);
    for (const auto& m : g.member_ids) w.writeString(3, m, true);
    return w.take();
}

inline std::vector<uint8_t> encodeAppRequest(const AppRequest& r) {
    PbWriter s;
    switch (r.kind) {
        case AppRequest::Kind::GetAppState:
        case AppRequest::Kind::Logout:
        case AppRequest::Kind::ListContacts:
        case AppRequest::Kind::ListConversations:
        case AppRequest::Kind::GetSettings:
        case AppRequest::Kind::ListGroups:
        case AppRequest::Kind::ListContactGroups:
            break;
        case AppRequest::Kind::DiscoverServers:
            s.writeUInt32(1, static_cast<uint32_t>(r.number1));
            break;
        case AppRequest::Kind::SetServer:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::RegisterAccount:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeString(3, r.text3);
            s.writeString(4, r.text4);
            s.writeString(5, r.text5);
            s.writeString(6, r.text6);
            break;
        case AppRequest::Kind::Login:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::SaveContactGroups:
            for (const auto& g : r.groups)
                s.writeSubmessage(1, encodeContactGroup(g));
            break;
        case AppRequest::Kind::ListDirectory:
            s.writeString(1, r.text1);
            break;
        case AppRequest::Kind::AddContact:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::UpdateContact:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeBool(3, r.flag1);
            break;
        case AppRequest::Kind::SafetyNumber:
            s.writeString(1, r.text1);
            break;
        case AppRequest::Kind::SetVerified:
            s.writeString(1, r.text1);
            s.writeBool(2, r.flag1);
            break;
        case AppRequest::Kind::ListMessages:
            s.writeString(1, r.text1);
            s.writeUInt64(2, r.number1);
            s.writeUInt32(3, static_cast<uint32_t>(r.number2));
            break;
        case AppRequest::Kind::SendText:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeString(3, r.text3);
            for (const auto& m : r.items) s.writeString(4, m, true);
            s.writeBool(5, r.flag1);
            break;
        case AppRequest::Kind::MarkRead:
        case AppRequest::Kind::Revoke:
        case AppRequest::Kind::GroupDetail:
        case AppRequest::Kind::ListAttachments:
        case AppRequest::Kind::DeleteConversation:
            s.writeString(1, r.text1);
            break;
        case AppRequest::Kind::DeleteMessages:
            s.writeString(1, r.text1);
            for (const auto& m : r.items) s.writeString(2, m, true);
            break;
        case AppRequest::Kind::SetConversationFlags:
            s.writeString(1, r.text1);
            s.writeBool(2, r.flag1);
            s.writeBool(3, r.flag2);
            break;
        case AppRequest::Kind::SaveDraft:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::CreateGroup:
            s.writeString(1, r.text1);
            for (const auto& m : r.items) s.writeString(2, m, true);
            break;
        case AppRequest::Kind::UpdateGroup:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeString(3, r.text3);
            s.writeString(4, r.text4);
            break;
        case AppRequest::Kind::GroupMemberOp:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            for (const auto& m : r.items) s.writeString(3, m, true);
            break;
        case AppRequest::Kind::SendAttachment:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeString(3, r.text3);
            s.writeString(4, r.text4);
            s.writeString(5, r.text5);
            s.writeUInt32(6, static_cast<uint32_t>(r.number1));
            s.writeUInt32(7, static_cast<uint32_t>(r.number2));
            break;
        case AppRequest::Kind::AttachmentAction:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::SaveAttachment:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::Search:
            s.writeString(1, r.text1);
            break;
        case AppRequest::Kind::SetSettings:
            s.writeString(1, r.text1);
            s.writeBool(2, r.flag1);
            s.writeBool(3, r.flag2);
            s.writeBool(4, r.flag3);
            break;
        case AppRequest::Kind::ExportBackup:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeBool(3, r.flag1);
            break;
        case AppRequest::Kind::ImportBackup:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
        case AppRequest::Kind::UploadMigrationBackup:
            s.writeString(1, r.text1);
            s.writeBool(2, r.flag1);
            break;
        case AppRequest::Kind::RestoreMigrationBackupFromServer:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            s.writeString(3, r.text3);
            s.writeString(4, r.text4);
            break;
        case AppRequest::Kind::UpdateProfile:
            s.writeString(1, r.text1);
            s.writeString(2, r.text2);
            break;
    }
    PbWriter w;
    w.writeSubmessage(static_cast<uint32_t>(r.kind), s.data());
    return w.take();
}

inline std::vector<uint8_t> encodePacket(const IpcPacket& pkt) {
    PbWriter w;
    w.writeUInt64(1, pkt.request_id);

    if (auto* p = std::get_if<AuthHandshakeRequest>(&pkt.payload)) {
        PbWriter sub;
        sub.writeString(1, p->token);
        sub.writeUInt32(2, p->protocol_version);
        w.writeSubmessage(2, sub.data());
    } else if (auto* p = std::get_if<PingRequest>(&pkt.payload)) {
        PbWriter sub;
        sub.writeInt64(1, p->client_timestamp_ms);
        sub.writeString(2, p->echo_payload);
        w.writeSubmessage(4, sub.data());
    } else if (auto* p = std::get_if<AppRequest>(&pkt.payload)) {
        w.writeSubmessage(20, encodeAppRequest(*p));
    } else if (auto* p = std::get_if<ShutdownRequest>(&pkt.payload)) {
        PbWriter sub;
        sub.writeString(1, p->reason);
        w.writeSubmessage(8, sub.data());
    }
    return w.take();
}

inline std::vector<uint8_t> encodeLengthPrefixedFrame(const IpcPacket& pkt) {
    auto body = encodePacket(pkt);
    uint32_t len = static_cast<uint32_t>(body.size());
    std::vector<uint8_t> frame(4 + body.size());
    frame[0] = static_cast<uint8_t>((len >> 24) & 0xFFu);
    frame[1] = static_cast<uint8_t>((len >> 16) & 0xFFu);
    frame[2] = static_cast<uint8_t>((len >> 8) & 0xFFu);
    frame[3] = static_cast<uint8_t>(len & 0xFFu);
    std::memcpy(frame.data() + 4, body.data(), body.size());
    return frame;
}

// --- Decoders ---

inline std::optional<Attachment> decodeAttachment(const uint8_t* d, size_t n) {
    Attachment a;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(a.attachment_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(a.msg_uuid)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(a.blob_id)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(a.file_name)) return std::nullopt; }
        else if (f == 5 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.file_size = v; }
        else if (f == 6 && wt == 2) { if (!rd.readString(a.mime_type)) return std::nullopt; }
        else if (f == 7 && wt == 2) { if (!rd.readString(a.local_path)) return std::nullopt; }
        else if (f == 8 && wt == 2) { if (!rd.readString(a.thumb_path)) return std::nullopt; }
        else if (f == 9 && wt == 2) { if (!rd.readString(a.transfer_state)) return std::nullopt; }
        else if (f == 10 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.transferred_bytes = v; }
        else if (f == 11 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.total_bytes = v; }
        else if (f == 12 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.width = static_cast<uint32_t>(v); }
        else if (f == 13 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.height = static_cast<uint32_t>(v); }
        else if (f == 14 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.is_image = v != 0; }
        else if (f == 15 && wt == 2) { if (!rd.readString(a.error)) return std::nullopt; }
        else if (f == 16 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; a.is_mine = v != 0; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return a;
}

inline std::optional<Message> decodeMessage(const uint8_t* d, size_t n) {
    Message m;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; m.local_id = v; }
        else if (f == 2 && wt == 2) { if (!rd.readString(m.msg_uuid)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(m.conv_id)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(m.sender_id)) return std::nullopt; }
        else if (f == 5 && wt == 2) { if (!rd.readString(m.sender_name)) return std::nullopt; }
        else if (f == 6 && wt == 2) { if (!rd.readString(m.msg_type)) return std::nullopt; }
        else if (f == 7 && wt == 2) { if (!rd.readString(m.text)) return std::nullopt; }
        else if (f == 8 && wt == 2) { if (!rd.readString(m.reply_to_uuid)) return std::nullopt; }
        else if (f == 9 && wt == 2) { if (!rd.readString(m.reply_preview)) return std::nullopt; }
        else if (f == 10 && wt == 2) { if (!rd.readString(m.send_status)) return std::nullopt; }
        else if (f == 11 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; m.created_at_ms = static_cast<int64_t>(v); }
        else if (f == 12 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; m.is_revoked = v != 0; }
        else if (f == 13 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; m.is_mine = v != 0; }
        else if (f == 14 && wt == 2) { std::string s; if (!rd.readString(s)) return std::nullopt; m.mentioned_ids.push_back(std::move(s)); }
        else if (f == 15 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; m.at_all = v != 0; }
        else if (f == 16 && wt == 2) {
            const uint8_t* p = nullptr;
            size_t sn = 0;
            if (!rd.readBytesSlice(p, sn)) return std::nullopt;
            auto a = decodeAttachment(p, sn);
            if (!a) return std::nullopt;
            m.attachment = std::move(*a);
            m.has_attachment = true;
        }
        else if (f == 17 && wt == 2) { if (!rd.readString(m.reply_sender_name)) return std::nullopt; }
        else if (f == 18 && wt == 2) { if (!rd.readString(m.reply_image_path)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return m;
}

inline std::optional<Conversation> decodeConversation(const uint8_t* d, size_t n) {
    Conversation c;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(c.conv_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(c.conv_type)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(c.peer_id)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(c.title)) return std::nullopt; }
        else if (f == 5 && wt == 2) { if (!rd.readString(c.last_msg_preview)) return std::nullopt; }
        else if (f == 6 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.last_msg_at_ms = static_cast<int64_t>(v); }
        else if (f == 7 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.unread_count = static_cast<uint32_t>(v); }
        else if (f == 8 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.at_me_count = static_cast<uint32_t>(v); }
        else if (f == 9 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.pinned = v != 0; }
        else if (f == 10 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.muted = v != 0; }
        else if (f == 11 && wt == 2) { if (!rd.readString(c.draft)) return std::nullopt; }
        else if (f == 12 && wt == 2) { std::string s; if (!rd.readString(s)) return std::nullopt; c.member_ids.push_back(std::move(s)); }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return c;
}

inline std::optional<Contact> decodeContact(const uint8_t* d, size_t n) {
    Contact c;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(c.user_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(c.nickname)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(c.remark)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(c.ik_sign_pub_hex)) return std::nullopt; }
        else if (f == 5 && wt == 2) { if (!rd.readString(c.ik_dh_pub_hex)) return std::nullopt; }
        else if (f == 6 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.verified = v != 0; }
        else if (f == 7 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.key_changed = v != 0; }
        else if (f == 8 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.blocked = v != 0; }
        else if (f == 9 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; c.online = v != 0; }
        else if (f == 10 && wt == 2) { if (!rd.readString(c.avatar)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return c;
}

inline std::optional<ContactGroup> decodeContactGroup(const uint8_t* d, size_t n) {
    ContactGroup g;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(g.group_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(g.name)) return std::nullopt; }
        else if (f == 3 && wt == 2) {
            std::string id;
            if (!rd.readString(id)) return std::nullopt;
            g.member_ids.push_back(std::move(id));
        } else if (!rd.skipField(wt)) return std::nullopt;
    }
    return g;
}

inline std::optional<ContactGroupList> decodeContactGroupList(const uint8_t* d, size_t n) {
    ContactGroupList l;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) {
            const uint8_t* p = nullptr;
            size_t sn = 0;
            if (!rd.readBytesSlice(p, sn)) return std::nullopt;
            auto g = decodeContactGroup(p, sn);
            if (!g) return std::nullopt;
            l.groups.push_back(std::move(*g));
        } else if (!rd.skipField(wt)) return std::nullopt;
    }
    return l;
}

inline std::optional<Member> decodeMember(const uint8_t* d, size_t n) {
    Member m;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(m.user_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(m.nickname)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(m.role)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return m;
}

inline std::optional<Group> decodeGroup(const uint8_t* d, size_t n) {
    Group g;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(g.group_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(g.name)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(g.announcement)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(g.my_alias)) return std::nullopt; }
        else if (f == 5 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; g.epoch = v; }
        else if (f == 6 && wt == 2) {
            const uint8_t* p = nullptr;
            size_t sn = 0;
            if (!rd.readBytesSlice(p, sn)) return std::nullopt;
            auto m = decodeMember(p, sn);
            if (!m) return std::nullopt;
            g.members.push_back(std::move(*m));
        } else if (f == 7 && wt == 2) { if (!rd.readString(g.owner_id)) return std::nullopt; }
        else if (f == 8 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; g.muted = v != 0; }
        else if (f == 9 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; g.pinned = v != 0; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return g;
}

inline std::optional<AppState> decodeAppState(const uint8_t* d, size_t n) {
    AppState s;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.account_exists = v != 0; }
        else if (f == 2 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.logged_in = v != 0; }
        else if (f == 3 && wt == 2) { if (!rd.readString(s.user_id)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(s.nickname)) return std::nullopt; }
        else if (f == 5 && wt == 2) { if (!rd.readString(s.server_addr)) return std::nullopt; }
        else if (f == 6 && wt == 2) { if (!rd.readString(s.server_fingerprint)) return std::nullopt; }
        else if (f == 7 && wt == 2) { if (!rd.readString(s.theme)) return std::nullopt; }
        else if (f == 8 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.enter_sends = v != 0; }
        else if (f == 9 && wt == 2) { if (!rd.readString(s.connection_state)) return std::nullopt; }
        else if (f == 10 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.password_set = v != 0; }
        else if (f == 11 && wt == 2) { if (!rd.readString(s.avatar)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return s;
}

inline std::optional<Account> decodeAccount(const uint8_t* d, size_t n) {
    Account a;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(a.user_id)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(a.nickname)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(a.server_addr)) return std::nullopt; }
        else if (f == 4 && wt == 2) { if (!rd.readString(a.server_name)) return std::nullopt; }
        else if (f == 5 && wt == 2) { if (!rd.readString(a.avatar)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return a;
}

inline std::optional<SafetyInfo> decodeSafety(const uint8_t* d, size_t n) {
    SafetyInfo s;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(s.digits)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(s.qr_payload)) return std::nullopt; }
        else if (f == 3 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.verified = v != 0; }
        else if (f == 4 && wt == 2) { if (!rd.readString(s.peer_id)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return s;
}

inline std::optional<Settings> decodeSettings(const uint8_t* d, size_t n) {
    Settings s;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(s.theme)) return std::nullopt; }
        else if (f == 2 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.enter_sends = v != 0; }
        else if (f == 3 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.close_to_tray = v != 0; }
        else if (f == 4 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.notifications = v != 0; }
        else if (f == 5 && wt == 2) { if (!rd.readString(s.server_addr)) return std::nullopt; }
        else if (f == 6 && wt == 2) { if (!rd.readString(s.server_fingerprint)) return std::nullopt; }
        else if (f == 7 && wt == 2) { if (!rd.readString(s.data_dir)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return s;
}

inline std::optional<ServerInfo> decodeServerInfo(const uint8_t* d, size_t n) {
    ServerInfo s;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 2) { if (!rd.readString(s.name)) return std::nullopt; }
        else if (f == 2 && wt == 2) { if (!rd.readString(s.host)) return std::nullopt; }
        else if (f == 3 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; s.port = static_cast<uint32_t>(v); }
        else if (f == 4 && wt == 2) { if (!rd.readString(s.fp_prefix)) return std::nullopt; }
        else if (f == 5 && wt == 2) { if (!rd.readString(s.fp_full)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return s;
}

inline std::optional<AppResponse> decodeAppResponse(const uint8_t* d, size_t n) {
    AppResponse r;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; r.ok = v != 0; }
        else if (f == 2 && wt == 2) { if (!rd.readString(r.error)) return std::nullopt; }
        else if (wt == 2 && f >= 10 && f <= 25) {
            const uint8_t* p = nullptr;
            size_t sn = 0;
            if (!rd.readBytesSlice(p, sn)) return std::nullopt;
            switch (f) {
                case 10: if (auto v = decodeAppState(p, sn)) r.result = std::move(*v); else return std::nullopt; break;
                case 11: {
                    ServerList l;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            auto si = decodeServerInfo(q, qn);
                            if (!si) return std::nullopt;
                            l.servers.push_back(std::move(*si));
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(l);
                    break;
                }
                case 12: if (auto v = decodeAccount(p, sn)) r.result = std::move(*v); else return std::nullopt; break;
                case 13: {
                    ContactList l;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            auto c = decodeContact(q, qn);
                            if (!c) return std::nullopt;
                            l.contacts.push_back(std::move(*c));
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(l);
                    break;
                }
                case 14: if (auto v = decodeContact(p, sn)) r.result = std::move(*v); else return std::nullopt; break;
                case 15: if (auto v = decodeSafety(p, sn)) r.result = std::move(*v); else return std::nullopt; break;
                case 16: {
                    ConversationList l;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            auto c = decodeConversation(q, qn);
                            if (!c) return std::nullopt;
                            l.conversations.push_back(std::move(*c));
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(l);
                    break;
                }
                case 17: {
                    MessageList l;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            auto m = decodeMessage(q, qn);
                            if (!m) return std::nullopt;
                            l.messages.push_back(std::move(*m));
                        } else if (sf == 2 && swt == 0) {
                            uint64_t v = 0;
                            if (!sr.readVarint(v)) return std::nullopt;
                            l.has_more = v != 0;
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(l);
                    break;
                }
                case 18: {
                    SendResult s;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) { if (!sr.readString(s.msg_uuid)) return std::nullopt; }
                        else if (sf == 2 && swt == 0) { uint64_t v; if (!sr.readVarint(v)) return std::nullopt; s.local_id = v; }
                        else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(s);
                    break;
                }
                case 19: if (auto v = decodeGroup(p, sn)) r.result = std::move(*v); else return std::nullopt; break;
                case 20: {
                    AttachmentList l;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            auto a = decodeAttachment(q, qn);
                            if (!a) return std::nullopt;
                            l.attachments.push_back(std::move(*a));
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(l);
                    break;
                }
                case 21: {
                    SearchResult s;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            if (sf == 1) { auto c = decodeContact(q, qn); if (!c) return std::nullopt; s.contacts.push_back(std::move(*c)); }
                            else if (sf == 2) { auto c = decodeConversation(q, qn); if (!c) return std::nullopt; s.groups.push_back(std::move(*c)); }
                            else if (sf == 3) { auto m = decodeMessage(q, qn); if (!m) return std::nullopt; s.messages.push_back(std::move(*m)); }
                        } else if (sf == 4 && swt == 2) {
                            if (!sr.readString(s.query)) return std::nullopt;
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(s);
                    break;
                }
                case 22: if (auto v = decodeSettings(p, sn)) r.result = std::move(*v); else return std::nullopt; break;
                case 23: r.result = Empty{}; break;
                case 24: {
                    GroupList l;
                    PbReader sr(p, sn);
                    while (!sr.atEnd()) {
                        uint32_t sf = 0; uint8_t swt = 0;
                        if (!sr.readTag(sf, swt)) return std::nullopt;
                        if (sf == 1 && swt == 2) {
                            const uint8_t* q = nullptr; size_t qn = 0;
                            if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                            auto g = decodeGroup(q, qn);
                            if (!g) return std::nullopt;
                            l.groups.push_back(std::move(*g));
                        } else if (!sr.skipField(swt)) return std::nullopt;
                    }
                    r.result = std::move(l);
                    break;
                }
                case 25: {
                    if (auto v = decodeContactGroupList(p, sn)) r.result = std::move(*v);
                    else return std::nullopt;
                    break;
                }
                default: break;
            }
        } else if (!rd.skipField(wt)) return std::nullopt;
    }
    return r;
}

inline std::optional<CoreEvent> decodeCoreEvent(const uint8_t* d, size_t n) {
    CoreEvent ev;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (wt != 2) {
            if (!rd.skipField(wt)) return std::nullopt;
            continue;
        }
        const uint8_t* p = nullptr;
        size_t sn = 0;
        if (!rd.readBytesSlice(p, sn)) return std::nullopt;

        switch (f) {
            case 1: {
                CoreReadyEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.data_dir)) return std::nullopt; }
                    else if (sf == 2 && swt == 2) { if (!sr.readString(e.ipc_endpoint)) return std::nullopt; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 2: {
                HeartbeatEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 0) { uint64_t v; if (!sr.readVarint(v)) return std::nullopt; e.core_timestamp_ms = static_cast<int64_t>(v); }
                    else if (sf == 2 && swt == 0) { uint64_t v; if (!sr.readVarint(v)) return std::nullopt; e.uptime_secs = v; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 3: {
                ConnectionStateEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.state)) return std::nullopt; }
                    else if (sf == 2 && swt == 2) { if (!sr.readString(e.detail)) return std::nullopt; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 4: {
                IncomingMessageEvent e;
                PbReader sr(p, sn);
                bool hasMsg = false, hasConv = false;
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (swt == 2) {
                        const uint8_t* q; size_t qn;
                        if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                        if (sf == 1) { auto m = decodeMessage(q, qn); if (!m) return std::nullopt; e.message = std::move(*m); hasMsg = true; }
                        else if (sf == 2) { auto c = decodeConversation(q, qn); if (!c) return std::nullopt; e.conversation = std::move(*c); hasConv = true; }
                        else if (!sr.skipField(swt)) return std::nullopt;
                    } else if (!sr.skipField(swt)) return std::nullopt;
                }
                if (!hasMsg) return std::nullopt;
                (void)hasConv;
                ev.kind = std::move(e);
                break;
            }
            case 5: case 6: case 7: case 8: {
                const uint8_t* q = nullptr; size_t qn = 0;
                PbReader sr(p, sn);
                bool found = false;
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (swt == 2) {
                        if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                        if (sf == 1) found = true;
                    } else if (!sr.skipField(swt)) return std::nullopt;
                }
                if (!found) return std::nullopt;
                if (f == 5) { auto v = decodeConversation(q, qn); if (!v) return std::nullopt; ConversationChangedEvent e; e.conversation = std::move(*v); ev.kind = std::move(e); }
                else if (f == 6) { auto v = decodeMessage(q, qn); if (!v) return std::nullopt; MessageUpdatedEvent e; e.message = std::move(*v); ev.kind = std::move(e); }
                else if (f == 7) { auto v = decodeContact(q, qn); if (!v) return std::nullopt; ContactChangedEvent e; e.contact = std::move(*v); ev.kind = std::move(e); }
                else { auto v = decodeGroup(q, qn); if (!v) return std::nullopt; GroupChangedEvent e; e.group = std::move(*v); ev.kind = std::move(e); }
                break;
            }
            case 9: {
                TransferProgressEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.attachment_id)) return std::nullopt; }
                    else if (sf == 2 && swt == 2) { if (!sr.readString(e.msg_uuid)) return std::nullopt; }
                    else if (sf == 3 && swt == 0) { uint64_t v; if (!sr.readVarint(v)) return std::nullopt; e.transferred = v; }
                    else if (sf == 4 && swt == 0) { uint64_t v; if (!sr.readVarint(v)) return std::nullopt; e.total = v; }
                    else if (sf == 5 && swt == 2) { if (!sr.readString(e.state)) return std::nullopt; }
                    else if (sf == 6 && swt == 2) { if (!sr.readString(e.error)) return std::nullopt; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 10: {
                IdentityKeyChangedEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.peer_id)) return std::nullopt; }
                    else if (sf == 2 && swt == 2) { if (!sr.readString(e.display_name)) return std::nullopt; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 11: {
                ToastEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.text)) return std::nullopt; }
                    else if (sf == 2 && swt == 0) { uint64_t v; if (!sr.readVarint(v)) return std::nullopt; e.level = static_cast<int32_t>(v); }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 12: {
                LoggedOutEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.reason)) return std::nullopt; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 13: {
                ConversationRemovedEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) { if (!sr.readString(e.conv_id)) return std::nullopt; }
                    else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            case 14: {
                ContactGroupsChangedEvent e;
                PbReader sr(p, sn);
                while (!sr.atEnd()) {
                    uint32_t sf; uint8_t swt;
                    if (!sr.readTag(sf, swt)) return std::nullopt;
                    if (sf == 1 && swt == 2) {
                        const uint8_t* q = nullptr;
                        size_t qn = 0;
                        if (!sr.readBytesSlice(q, qn)) return std::nullopt;
                        auto v = decodeContactGroupList(q, qn);
                        if (!v) return std::nullopt;
                        e.groups = std::move(*v);
                    } else if (!sr.skipField(swt)) return std::nullopt;
                }
                ev.kind = std::move(e);
                break;
            }
            default:
                break;
        }
    }
    return ev;
}

inline std::optional<AuthHandshakeResponse> decodeAuthHandshakeResp(const uint8_t* d, size_t n) {
    AuthHandshakeResponse r;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; r.accepted = v != 0; }
        else if (f == 2 && wt == 2) { if (!rd.readString(r.core_version)) return std::nullopt; }
        else if (f == 3 && wt == 2) { if (!rd.readString(r.message)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return r;
}

inline std::optional<PongResponse> decodePong(const uint8_t* d, size_t n) {
    PongResponse r;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; r.client_timestamp_ms = static_cast<int64_t>(v); }
        else if (f == 2 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; r.core_timestamp_ms = static_cast<int64_t>(v); }
        else if (f == 3 && wt == 2) { if (!rd.readString(r.echo_payload)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return r;
}

inline std::optional<ErrorResponse> decodeError(const uint8_t* d, size_t n) {
    ErrorResponse r;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; r.code = static_cast<uint32_t>(v); }
        else if (f == 2 && wt == 2) { if (!rd.readString(r.message)) return std::nullopt; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return r;
}

inline std::optional<ShutdownResponse> decodeShutdownResp(const uint8_t* d, size_t n) {
    ShutdownResponse r;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) { uint64_t v; if (!rd.readVarint(v)) return std::nullopt; r.ok = v != 0; }
        else if (!rd.skipField(wt)) return std::nullopt;
    }
    return r;
}

inline std::optional<IpcPacket> decodePacket(const uint8_t* d, size_t n) {
    IpcPacket pkt;
    PbReader rd(d, n);
    while (!rd.atEnd()) {
        uint32_t f = 0;
        uint8_t wt = 0;
        if (!rd.readTag(f, wt)) return std::nullopt;
        if (f == 1 && wt == 0) {
            if (!rd.readVarint(pkt.request_id)) return std::nullopt;
        } else if (wt == 2) {
            const uint8_t* p = nullptr;
            size_t sn = 0;
            if (!rd.readBytesSlice(p, sn)) return std::nullopt;
            if (f == 3) {
                auto v = decodeAuthHandshakeResp(p, sn);
                if (!v) return std::nullopt;
                pkt.payload = std::move(*v);
            } else if (f == 5) {
                auto v = decodePong(p, sn);
                if (!v) return std::nullopt;
                pkt.payload = std::move(*v);
            } else if (f == 6) {
                auto v = decodeError(p, sn);
                if (!v) return std::nullopt;
                pkt.payload = std::move(*v);
            } else if (f == 7) {
                auto v = decodeCoreEvent(p, sn);
                if (!v) return std::nullopt;
                pkt.payload = std::move(*v);
            } else if (f == 9) {
                auto v = decodeShutdownResp(p, sn);
                if (!v) return std::nullopt;
                pkt.payload = std::move(*v);
            } else if (f == 21) {
                auto v = decodeAppResponse(p, sn);
                if (!v) return std::nullopt;
                pkt.payload = std::move(*v);
            }
        } else if (!rd.skipField(wt)) {
            return std::nullopt;
        }
    }
    return pkt;
}

} // namespace lanwechat::ipc
