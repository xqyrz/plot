//
// 进程内消息总线封装（nng inproc + topic pub/sub，MQTT 风格）
//
// 拓扑（全部在同一进程 app.exe 内）：
//   broker : 一个 SUB(socket 绑定 in) + 一个 PUB(socket 绑定 out)，线程内 recv->send 转发
//   任意节点: BusClient 自带 PUB(dial in) + SUB(dial out)
//     -> 任何节点都能 publish / subscribe，节点之间直接通信，不依赖中心服务端
//     -> 节点只认 topic（对应 CAN 的 id），不关心消息来自谁
//
// topic 规则（简化 MQTT）：
//   "+" 匹配单层，"#" 匹配多层（须在末尾）；空前缀 "" 不匹配。
//   例：io/+/status 匹配 io/DEV1/status；io/# 匹配 io 及 io/anything。
//
// 帧格式：body = [topic]\n[UTF-8 JSON]
//   请求应答（用 pub/sub 模拟 REQ/REP）：
//     request(topic, payload, cb) 生成唯一 reply topic 并临时订阅，
//     payload 内嵌 "reply_to" 字段；对端 publish 到该 reply topic 即回调 cb。
//
// nngd.dll 由 app 与所有插件共同链接 => 共享同一 nng 实例 => inproc 跨模块连通。
//
// 线程约定：
//   BusBroker : nng_device 独占一个线程（阻塞转发）。
//   BusClient : PUB 由调用线程发送（内部加锁）；SUB 由独立线程接收，
//               回调在该 SUB 线程执行，访问 UI 需转发到 GUI 线程。
//
#ifndef MV_MSGBUS_H
#define MV_MSGBUS_H

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <nng/nng.h>
#include <nng/protocol/pubsub0/pub.h>
#include <nng/protocol/pubsub0/sub.h>

#include "iomsg.h"

namespace msgbus {

// 进程内 broker 地址（inproc 全局可见）
inline constexpr const char* kAddrIn  = "inproc://mv/bus/in";   // 各节点 PUB -> broker SUB
inline constexpr const char* kAddrOut = "inproc://mv/bus/out";  // broker PUB -> 各节点 SUB

// =====================================================================
// topic 匹配（简化 MQTT）：+ 单层通配，# 多层通配
// =====================================================================
inline bool topicMatch(const std::string& pattern, const std::string& topic)
{
    // 按 '/' 拆段
    auto split = [](const std::string& s) {
        std::vector<std::string> out;
        size_t start = 0;
        while (start <= s.size()) {
            size_t p = s.find('/', start);
            if (p == std::string::npos) { out.push_back(s.substr(start)); break; }
            out.push_back(s.substr(start, p - start));
            start = p + 1;
        }
        return out;
    };
    const std::vector<std::string> pat = split(pattern);
    const std::vector<std::string> top = split(topic);

    size_t i = 0;
    for (; i < pat.size(); ++i) {
        const std::string& seg = pat[i];
        if (seg == "#") return i + 1 == pat.size();  // # 只能出现在末尾，匹配剩余所有层
        if (i >= top.size()) return false;
        if (seg == "+") continue;                    // + 匹配单层（含空层）
        if (seg != top[i]) return false;
    }
    return i == top.size();
}

// =====================================================================
// JSON 帧编解码：[topic]\n[json]
// =====================================================================
inline std::string makeFrame(const std::string& topic, const std::string& json)
{
    return topic + "\n" + json;
}
inline bool splitFrame(const std::string& frame, std::string& topic, std::string& json)
{
    const size_t p = frame.find('\n');
    if (p == std::string::npos) return false;
    topic = frame.substr(0, p);
    json  = frame.substr(p + 1);
    return !topic.empty();
}
inline std::string toJsonBytes(const QJsonObject& obj)
{
    const QByteArray ba = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    return std::string(ba.constData(), static_cast<size_t>(ba.size()));
}
inline bool fromJsonBytes(const std::string& bytes, QJsonObject& out)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(
                QByteArray(bytes.data(), static_cast<int>(bytes.size())), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;
    out = doc.object();
    return true;
}
// 消息类型需提供 toJson()/fromJson()（见 iomsg.h）
template <class Msg> inline std::string serializeMsg(const Msg& msg) { return toJsonBytes(msg.toJson()); }
template <class Msg> inline bool parseMsg(const std::string& bytes, Msg& out)
{
    QJsonObject obj;
    if (!fromJsonBytes(bytes, obj)) return false;
    out = Msg::fromJson(obj);
    return true;
}

// =====================================================================
// BusBroker —— 进程内 topic 路由器（nng_device 桥接 SUB -> PUB）
// =====================================================================
class BusBroker {
public:
    BusBroker() = default;
    BusBroker(const BusBroker&) = delete;
    BusBroker& operator=(const BusBroker&) = delete;
    ~BusBroker() { stop(); }

    bool start()
    {
        if (running_.exchange(true)) return true;
        if (nng_sub0_open(&in_) != 0) { running_ = false; return false; }
        if (nng_pub0_open(&out_) != 0) { nng_close(in_); running_ = false; return false; }

        // broker 的 SUB 接收所有 topic（空前缀 = 订阅全部）
        nng_socket_set(in_, NNG_OPT_SUB_SUBSCRIBE, "", 0);
        // recv 超时让转发循环能检查 running_ 优雅退出
        nng_socket_set_ms(in_, NNG_OPT_RECVTIMEO, 200);

        if (nng_listen(in_, kAddrIn, nullptr, 0) != 0 ||
            nng_listen(out_, kAddrOut, nullptr, 0) != 0) {
            nng_close(in_); nng_close(out_); running_ = false; return false;
        }
        // 注意：nng_device 要求 RAW socket，不能直接桥接普通 PUB/SUB（返回 EINVAL）。
        // 因此这里用普通 socket 手动 recv -> send 转发，语义等价且可靠。
        thread_ = std::thread([this]() { forwardLoop(); });
        return true;
    }

    void stop()
    {
        if (!running_.exchange(false)) return;
        if (thread_.joinable()) thread_.join();
        nng_close(in_);
        nng_close(out_);
    }

private:
    void forwardLoop()
    {
        while (running_.load()) {
            nng_msg* m = nullptr;
            if (nng_recvmsg(in_, &m, 0) == 0 && m) {
                // 非阻塞转发：无订阅者时 PUB 会丢弃，属预期行为
                if (nng_sendmsg(out_, m, NNG_FLAG_NONBLOCK) != 0) nng_msg_free(m);
            }
        }
    }

    nng_socket in_{0}, out_{0};
    std::atomic<bool> running_{false};
    std::thread thread_;
};

// =====================================================================
// BusClient —— 任意节点：PUB 发布 + SUB 订阅 + request 请求应答
// =====================================================================
class BusClient {
public:
    using TopicHandler = std::function<void(const std::string& topic, const QJsonObject& payload)>;
    using ReplyHandler = std::function<void(const QJsonObject& reply)>;
    using SubHandle = uint64_t;

    BusClient() = default;
    BusClient(const BusClient&) = delete;
    BusClient& operator=(const BusClient&) = delete;
    ~BusClient() { stop(); }

    bool start()
    {
        if (running_.exchange(true)) return true;
        if (nng_pub0_open(&pub_) != 0)
        {
            running_ = false;
            return false;
        }
        if (nng_sub0_open(&sub_) != 0)
        {
            nng_close(pub_); running_ = false;
            return false;
        }

        nng_socket_set_ms(pub_, NNG_OPT_SENDTIMEO, 500);
        nng_socket_set_ms(sub_, NNG_OPT_RECVTIMEO, 200);

        if (nng_dial(pub_, kAddrIn, nullptr, NNG_FLAG_NONBLOCK) != 0 ||
            nng_dial(sub_, kAddrOut, nullptr, NNG_FLAG_NONBLOCK) != 0) {
            nng_close(pub_); nng_close(sub_); running_ = false; return false;
        }
        // 订阅全部 topic，匹配在应用层做（支持 +/#，且可动态增删无需动 socket）
        nng_socket_set(sub_, NNG_OPT_SUB_SUBSCRIBE, "", 0);

        thread_ = std::thread(&BusClient::recvLoop, this);
        return true;
    }

    void stop()
    {
        if (!running_.exchange(false)) return;
        if (thread_.joinable()) thread_.join();
        nng_close(pub_);
        nng_close(sub_);
    }

    // 订阅 topic filter，返回句柄用于取消；handler 在 SUB 线程调用
    SubHandle subscribe(const std::string& filter, TopicHandler handler)
    {
        std::lock_guard<std::mutex> lk(subsMutex_);
        const SubHandle h = nextHandle_++;
        subs_.push_back(Subscription{h, filter, std::move(handler), false, 0});
        return h;
    }

    void unsubscribe(SubHandle h)
    {
        std::lock_guard<std::mutex> lk(subsMutex_);
        subs_.erase(std::remove_if(subs_.begin(), subs_.end(),
                                   [h](const Subscription& s) { return s.handle == h; }),
                    subs_.end());
    }

    // 发布：topic + JSON 载荷
    bool publish(const std::string& topic, const QJsonObject& payload)
    {
        if (!running_.load() || topic.empty()) return false;
        const std::string frame = makeFrame(topic, toJsonBytes(payload));
        nng_msg* m = nullptr;
        if (nng_msg_alloc(&m, frame.size()) != 0) return false;
        std::memcpy(nng_msg_body(m), frame.data(), frame.size());
        std::lock_guard<std::mutex> lk(pubMutex_);
        if (nng_sendmsg(pub_, m, 0) != 0) return false;  // 失败时 msg 由 nng 释放
        return true;
    }

    // 请求应答（pub/sub 模拟 REQ/REP）：
    //   生成唯一 reply topic 并一次性订阅；payload 写入 "reply_to"；
    //   对端 publish 到 reply topic 即触发 cb；超时自动取消订阅。
    bool request(const std::string& topic, const QJsonObject& payload,
                 ReplyHandler cb, int timeoutMs = 1500)
    {
        if (!running_.load()) return false;
        const std::string replyTopic = "reply/"+topic+"/"+ clientId_ + "/" + std::to_string(nextReq_.fetch_add(1));
        const int64_t deadline = nowMs() + timeoutMs;
        {
            std::lock_guard<std::mutex> lk(subsMutex_);
            subs_.push_back(Subscription{nextHandle_++, replyTopic,
                                         [this, cb](const std::string&, const QJsonObject& p) {
                                             if (cb) cb(p);
                                         }, true, deadline});
        }
        QJsonObject obj;
        obj["replyID"] = QString::fromStdString(replyTopic);
        return publish("reply/"+topic, obj);
    }

private:
    static int64_t nowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static std::string makeClientId()
    {
        static std::atomic<uint64_t> seq{0};
        return "n" + std::to_string(seq.fetch_add(1) + 1);
    }

    struct Subscription {
        SubHandle handle;
        std::string filter;
        TopicHandler handler;
        bool once;        // 一次性（request 应答）：收到首条后移除
        int64_t deadline; // once 的超时时刻（ms，steady）；0 表示无
    };

    void expireOnce()
    {

        const int64_t now = nowMs();
        std::lock_guard<std::mutex> lk(subsMutex_);
        subs_.erase(std::remove_if(subs_.begin(), subs_.end(),
                                   [now](const Subscription& s) {
                                       if ( s.once && s.deadline != 0 && now > s.deadline)
                                       {
                                           qWarning()
                                           <<QString::fromStdString(s.filter)
                                           <<s.deadline
                                           <<":timeout";
                                           return true;
                                       }
                                       return false;
                                   }),
                    subs_.end());
    }

    void recvLoop()
    {
        while (running_.load()) {
            nng_msg* m = nullptr;
            if (nng_recvmsg(sub_, &m, 0) != 0 || !m) {
                expireOnce();   // 超时也清理过期应答订阅
                continue;
            }
            const std::string frame(reinterpret_cast<const char*>(nng_msg_body(m)), nng_msg_len(m));

            nng_msg_free(m);

            std::string topic, json;
            if (!splitFrame(frame, topic, json)) continue;
            QJsonObject payload;
            if (!fromJsonBytes(json, payload)) continue;
           // qDebug()<<QString::fromStdString(topic)<<QString::fromStdString(json);
            // 先复制匹配的 handler，锁外回调（避免回调内 subscribe/unsubscribe 死锁）
            std::vector<TopicHandler> matched;
            std::vector<SubHandle> onceHandles;
            {
                std::lock_guard<std::mutex> lk(subsMutex_);
                for (const Subscription& s : subs_) {
                    if (!topicMatch(s.filter, topic)) continue;//匹配key
                    matched.push_back(s.handler);
                    if (s.once) onceHandles.push_back(s.handle);
                }
            }
            for (TopicHandler& h : matched) h(topic, payload);
            if (!onceHandles.empty()) {
                std::lock_guard<std::mutex> lk(subsMutex_);
                subs_.erase(std::remove_if(subs_.begin(), subs_.end(),
                                           [&onceHandles](const Subscription& s) {
                                               return std::find(onceHandles.begin(), onceHandles.end(), s.handle)
                                                      != onceHandles.end();
                                           }),
                            subs_.end());
            }
        }
    }

    nng_socket pub_{0}, sub_{0};
    std::atomic<bool> running_{false};
    std::mutex pubMutex_;
    std::mutex subsMutex_;
    std::list<Subscription> subs_;
    SubHandle nextHandle_ = 1;
    std::atomic<uint64_t> nextReq_{0};
    std::string clientId_ = makeClientId();
    std::thread thread_;
};

} // namespace msgbus
#endif // MV_MSGBUS_H
